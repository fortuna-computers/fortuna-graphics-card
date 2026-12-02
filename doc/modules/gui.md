# GUI module (GUI mode, window manager v1, final)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [tasks](../tasks.md) section 17.

The host is Fortuna 7, an ESP32-S3 computer whose OS includes a window manager (WM). The WM and the applications run on the host; the card is the X-server-like part: it keeps the window table, clips drawing to windows, hit-tests the mouse and tells the host what to repaint.

Constraints that shape the design: RAM is scarce (a 640x480 4 bpp framebuffer is ~150 KB on a Pico 2) and SPI (~1.2 MHz) can't send a frame per frame. So **windows own no pixels**: they all share the single framebuffer, as in X11 without backing store. Whatever a window loses when it's covered is gone; the card asks the host to redraw it (Expose) when it shows again.

## Modes

- The card has four modes: terminal (serial), graphics with single buffer, graphics with double buffer (mostly for games), and **GUI mode**: single buffer plus the window table. The mode-switch command (0x01) gets a GUI value, with a resolution like the others.
- Entering GUI mode creates **window 0, the root**: full screen, insets 0, filled with its background color, with one Expose sent for it. The focus starts on it. **The WM owns window 0**: it draws the desktop and gets its events.
- Any mode switch, including leaving GUI mode or switching GUI mode to another resolution, destroys every window.

## Windows

- A flat list, no subwindows. Each window is a **top-level window** or a **popup** (a flag). Popups aren't managed by the WM (no decorations, no zones, no move or resize by the card) and always stack above normal windows. One flag bit is reserved for "always on top" (version 2).
- **IDs are chosen by the host** (16 bits; 0 is the root). The host should not reuse an ID right away, since events for the old window may still be on their way. When a window is destroyed, the card also drops its events still in the queue.
- **Create = the window appears on screen; destroy = it disappears.** There is no separate map/unmap: a hidden (minimized) window is a destroyed one, recreated when shown.
- Per-window state: id, rectangle (the outer one, frame included), stacking position, background color, flags (popup, motion events, reserved always-on-top), frame insets, zone set.
- A new window goes on top of its layer (normal windows or popups). Creating a window doesn't change the focus: the WM sends set focus if it wants to.
- **Background color 255 = none:** the card doesn't fill exposed areas, for windows that repaint everything they're asked to.
- **Maximum windows:** a compile-time parameter (`FORTUNA_GUI_MAX_WINDOWS`, e.g. 32, root included), reported by the info query. The host checks before creating. A create that doesn't fit, or whose ID is in use, is read in full, dropped and logged, like uploads.
- The root can't be destroyed, configured, restacked or given insets or zones: those commands are dropped and logged for window 0.

### Automatic placement (for now)

- Create with x = y = -32768 means "place it for me". The card cascades from the top-left: the first window at (step, step), each next one a step down and right (step = `FORTUNA_GUI_CASCADE_STEP`, e.g. 24 px); when a window would leave the screen, the cascade starts again at the top-left.
- w = h = 0 means a default size: half the screen in each direction.
- When the card chose the position or the size, it sends a "configured" event with the final geometry. WM-driven placement is for later.

## Frame, client, insets, targets

- Each window has **insets** (top, left, bottom, right), set by the WM. They split the window into a **frame** (the ring the WM draws its decorations into) and a **client area** (the application's). The card never draws decorations itself. Popups and borderless windows have insets of 0 (insets on a popup are dropped and logged). Insets larger than the window leave an empty client area.
- **Set target (window, client | frame):** the drawing commands 0x20–0x2B then draw into that part. Client coordinates have (0, 0) at the client area's top-left, frame coordinates at the window's outer corner. Drawing is clipped to that part and to the parts of it not covered by other windows. Target window 0 is the root (its client area is the whole screen). The frame part of a window is the window minus its client area, so frame drawing never touches the client.
- Entering GUI mode targets the root's client area. Setting a target that doesn't exist, or destroying the current target window, leaves no target: drawing commands are then read, dropped and logged until a new target is set.
- **The card does all the clipping**, from window positions and stacking. The framebuffer gets a clip rectangle (today primitives clip only to the screen bounds), checked in `fb_set_pixel` / `fb_hline`. A target whose visible area is several rectangles runs each command once per rectangle, skipping rectangles the command's bounding box doesn't touch.
- Visible regions are lists of rectangles (X11-style YX-banded), computed on demand into a static scratch buffer (e.g. 64 rectangles). If more are needed, they are merged conservatively, never adding area that belongs to another window (so a part of the window may go undrawn; see Open questions).

## Zones

- The WM defines **zones** on the frame: rectangles, each with an action: move, resize (which edge or corner), or button N.
- Zones live in **zone sets** (proposal, see Open questions): `FORTUNA_GUI_ZONE_SETS` sets (e.g. 8) of up to `FORTUNA_GUI_MAX_ZONES` zones (e.g. 16). The WM defines a set once per window style (normal, dialog, tool window) and points each window at one. New normal windows use set 0; popups and the root have none. Redefining a set applies at once to every window using it.
- A zone is given by two corners in frame coordinates, each coordinate anchored on its own: start (x1, y1) ≥ 0 counts from the left/top and < 0 from the right/bottom; end (x2, y2), exclusive, > 0 counts from the left/top and ≤ 0 from the right/bottom (0 = the edge). So zones stay correct when a window resizes, and can stretch (a title bar up to the buttons). Example on a window with a 20 px title bar and a 4 px border: title bar = (4, 4)–(-44, 24), close button = (-24, 4)–(-4, 24), bottom-right corner = (-8, -8)–(0, 0).
- Zones are checked in list order and the first match wins. A zone that resolves to empty on a tiny window is ignored. Zones apply only to presses in the frame; the client area always wins.

## Input and focus

- **Every event goes to the host's WM first.** The card tags each event with its window: keyboard events with the focused window; mouse events with the hit-tested window and part, in that part's coordinates. The WM handles, forwards or drops it. So the card has no key grabs: Alt+Tab and other shortcuts are WM logic.
  - Note for the client library docs: if the WM swallows a key press it must swallow the release too, and applications should read the modifier bits every event carries rather than track modifier keys themselves.
- **Press of a mouse button** (left, right or middle): the card hit-tests, topmost window first. It **raises and focuses** the window pressed and sends "focus changed" if the focus moved. In the client area, the press goes out as a mouse-button event in client coordinates. In the frame, a left-button press is checked against the window's zones:
  - **move:** the card drags the window itself at 60 Hz, copying its pixels (see Move below), and sends "configured" on release;
  - **resize** (an edge or a corner): the card draws a rubber-band outline as a video overlay (like `box_overlay`, never touching the framebuffer) and sends "resize requested" with the outline's geometry on release; the host decides and sends configure. The outline never gets smaller than the insets plus one client pixel;
  - **button N:** "frame button N" events, at the press and at the release (whether the pointer is still inside the zone); the WM decides what it means (minimize, maximize, close…).
  - Presses in the frame that hit no zone, and right or middle presses there, go out as mouse-button events in frame coordinates.
  - While the card drags or resizes, it sends no mouse events.
- **Wheel** notches go to the window under the pointer, without raising or focusing it.
- **Implicit pointer grab:** while a mouse button is held, mouse events keep going to the window and part where it was pressed, with coordinates relative to it (they can be negative or past its size).
- **Mouse motion** is enabled per window (a flag at create, plus a command to change it); it replaces 0xF1 in GUI mode. Coordinates are relative to the part the pointer is in (or the grab's part).
- **Set focus (id):** WM command; it **always raises** the window too.
- **Focus when the focused window is destroyed:** the card gives it to the topmost remaining normal window (skipping popups), else window 0, and sends "focus changed".

## Window changes and exposure

- **Configure (id, x, y, w, h)** and **restack (id, raise | lower)** are the WM's commands. Maximize, minimize, close and placement policy are host-side, built on configure, destroy and create. Restack keeps the layers: a raised normal window stays under the popups, a lowered popup stays above the normal windows, and the root stays at the bottom.
- **Move (same size):** the card copies the window's visible pixels to the new place (an overlapping copy inside one buffer, like `fb_scroll`'s handling of direction and odd x offsets), then exposes only the moved window's parts that were covered before and are visible now, plus what it uncovered in the windows beneath.
- **Resize (any size change), insets change:** the whole window is exposed, frame and client.
- **Create, destroy, restack:** exposes what becomes visible (all of a new window; under a destroyed one, whatever it uncovers; under a lowered one, what the windows above it uncover).
- **Exposure:** for each newly visible area, the card fills it with the window's background (unless it's none), then queues Expose events: window, part (client or frame), rectangle in that part's coordinates, and how many rectangles are still to come for that window (like X11's count; 0 = last). A part that would need more than `FORTUNA_GUI_EXPOSE_RECTS` rectangles (e.g. 4) gets one rectangle covering its whole exposed area instead.
- **An Expose is never lost:** when the event queue is full, the card drops the oldest event that isn't an Expose. If the queue holds only Exposes, the queued Exposes of the window being exposed are replaced by one whole-part Expose for each of its parts.
- **Event queue:** grows to 1024 events (`FORTUNA_EVENT_QUEUE_SIZE`; see Open questions about its memory).

## Proposed protocol (needs Andre's approval)

Not in [protocol.md](../protocol.md) yet: it moves there once approved (task 17.2). Conventions as in protocol.md: little endian, signed 16-bit coordinates, unsigned 16-bit sizes, color byte with 255 = none, and every command read in full even when it is dropped (logged, no event).

### Mode switch (0x01) and info query (0x00)

- Mode-switch byte, upper 4 bits: **3 = GUI mode** (single buffer), with any resolution offered for single buffer (same resolution capabilities). Double buffer isn't available in GUI mode.
- Info response: the "current mode" byte can now say 3; one new field at the end, **maximum windows** (1 byte, root included; 0 = this card has no GUI mode). The response grows to 20 bytes and the protocol version goes up by one.

### Commands (0x90–0x99)

Taken from the reserved range 0x90–0xEF (0x80–0x8F stays with surfaces). Outside GUI mode, all of them are read, dropped and logged.

| Opcode | Command | Parameters |
| --- | --- | --- |
| 0x90 | Create window | id (16 bits), x, y (signed 16 bits; x = y = -32768: placed by the card), width, height (16 bits; both 0: default size), background color (255 = none), flags (1 byte), insets top, left, bottom, right (16 bits each) |
| 0x91 | Destroy window | id |
| 0x92 | Configure | id, x, y, width, height |
| 0x93 | Restack | id, where (1 byte: 0 = raise, 1 = lower) |
| 0x94 | Set focus | id (raises it too) |
| 0x95 | Set target | id, part (1 byte: 0 = client, 1 = frame) |
| 0x96 | Set insets | id, top, left, bottom, right (16 bits each) |
| 0x97 | Window motion events | id, on (1 byte: 0 = off, other = on) |
| 0x98 | Define zone set | set (1 byte, 0–7), count (1 byte, up to 16), then each zone: x1, y1, x2, y2 (signed 16 bits), action (1 byte) |
| 0x99 | Window zone set | id, set (1 byte; 255 = none) |

- Create flags: bit 0 popup, bit 1 motion events, bit 2 always on top (reserved for version 2: must be 0), bits 3–7 reserved. A reserved bit set drops the create (logged), like the advanced image's options.
- Create is dropped when: the id is 0 or in use, the table is full, only one of width and height is 0. A popup's insets must be 0.
- Zone actions: 1 = move; resize 2 = top, 3 = bottom, 4 = left, 5 = right, 6 = top-left, 7 = top-right, 8 = bottom-left, 9 = bottom-right; 0x80 + N = button N (0–127); others reserved (the zone set is dropped).
- Drawing commands in GUI mode: 0x20–0x2B draw into the target part (0x20 clear fills the part's visible area). 0x2C waits for the VSync, as with a single buffer. 0x2D works as before. **0x2E scroll is dropped** (a window-aware scroll is deferred). **0xF1 is dropped**: motion events are per window (0x97).

### Events

The two free event types are taken: 5 = Expose, 6 = window event. Bit 4 is 0 unless said otherwise; bits 3..0 carry the modifiers, as in every event.

**Expose (type 5, first byte 0xA0 + modifiers)**, 13 bytes:

| Field | Size |
| --- | --- |
| Header | 1 byte |
| Window id | 16 bits |
| Part | 1 byte (0 = client, 1 = frame) |
| X, Y | signed 16 bits each, in the part's coordinates |
| Width, height | 16 bits each |
| Count | 1 byte: Exposes still to come for this window (0 = last) |

**Window event (type 6, first byte 0xC0 + modifiers, + 0x10 for a press)**: header, subtype (1 byte), window id (16 bits), then the subtype's data:

| Subtype | Event | Data | Size |
| --- | --- | --- | --- |
| 0 | Configured | x, y (signed 16 bits), width, height (16 bits): the geometry the card chose (automatic placement, move by drag) | 12 bytes |
| 1 | Resize requested | x, y, width, height: the rubber band's geometry at release (x, y change when a left or top edge is dragged) | 12 bytes |
| 2 | Frame button | button N (1 byte), inside (1 byte: 1 = the pointer is in the zone); bit 4 of the header = pressed (1) / released (0) | 6 bytes |
| 3 | Reserved (close requested, see Open questions) | | |
| 4 | Focus changed | previous focused window id (16 bits); the event's window is the new one | 6 bytes |
| 5–255 | Reserved | | |

**Keyboard and mouse events in GUI mode** keep their layouts and get a tag at the end:

| Event | GUI-mode layout | Size |
| --- | --- | --- |
| Keyboard | header, key code, character (1–4 bytes UTF-8), **window id** (16 bits): the focused window | 5–8 bytes |
| Mouse button | header, button, X, Y (**signed**, in the part's coordinates), **window id**, **part** | 9 bytes |
| Mouse motion | header, X, Y (**signed**, in the part's coordinates), relative X, Y, buttons, **window id**, **part** | 13 bytes |

## Memory (estimates)

- Window table: about 32 bytes per window, ~1 KB for 32.
- Zone sets: 8 x 16 zones x 9 bytes, ~1.2 KB.
- Visible-region scratch: 64 rectangles x 8 bytes, 512 bytes.
- Event queue: today a ring of fixed 21-byte entries; 1024 of them would take ~21 KB (see Open questions).

## Deferred to later versions

Not designed yet:

- Save-under for menus and popups.
- Always on top (flag bit 2 reserved).
- Scrolling inside a window: a window-aware 0x2E, exposing areas copied from covered parts.
- Enter/leave events.
- Mouse cursor shapes.
- WM-driven placement.
- WM helpers: "keep on top", manual maximize.

## Open questions

1. **Event layouts depend on the mode.** Only types 5 and 6 are free, so GUI mode appends the window tag to the keyboard and mouse events instead of using new types. The host must know the mode to parse events (the client library's parser gets a GUI flag). Alternative: a "tagged input" window-event subtype carrying the whole input event, at the cost of more bytes per event.
2. **Mouse coordinates become signed** in GUI mode (the grab gives negative values). Outside GUI mode they stay as they are.
3. **Zone sets vs a template vs per-window zones.** The design left open whether zones are one template for all windows or set per window. Proposed: numbered zone sets (one set = a template; per-window choice through 0x99), cheaper in RAM than a list per window (~4.6 KB for 32 windows x 16 zones). Number of sets and zones per set to confirm.
4. **Close requested** (window-event subtype 3): nothing on the card produces it, since close buttons are frame buttons and shortcuts are WM logic. Reserved for now; drop it if the client library doesn't need it.
5. **Resize requested carries x, y too**, not only (w, h): dragging a left or top edge moves the window's corner.
6. **Frame buttons** send a press and a release (with "inside"), so the WM can draw a pressed look and cancel when the pointer leaves. Only the left button triggers zones; the alternative is any button.
7. **0xF1 in GUI mode** is dropped in favor of the per-window flag. The WM can't get motion over other windows' frames unless their motion flag is on; enough for v1?
8. **Event queue of 1024 events:** the queue stores fixed 21-byte entries, so 1024 would take ~21 KB of RAM on the Pico, most of it unused (GUI events are 4–13 bytes). Proposed: a byte ring (e.g. 8 KB) holding events back to back; and keep 64 outside GUI mode? Also the rule for a full queue (drop the oldest non-Expose, then merge Exposes) needs the ring to remove events from the middle.
9. **Configured on configure:** the card sends "configured" only when it chose the geometry (automatic placement, drag), not after the WM's own configure. X11 sends ConfigureNotify every time; is the echo wanted?
10. **Conservative region merging can leave a gap:** when a visible region needs more than 64 rectangles, merging drops area rather than drawing over another window, so some visible pixels go undrawn until the next Expose. Probably a corner case (`CORNER_CASES.md`) once measured.
11. **Clip rectangle vs an old decision:** DECISIONS.md (2026-11-27, "Framebuffer clipping and hline") said no clip rectangle since no command needed one, and framebuffer.md says the same; the GUI needs one (task 17.1 updates framebuffer.md).
12. **Info query grows by one byte** (maximum windows) and the protocol version goes up; hosts that check the version see it.
13. **Key release after a focus change:** a release is tagged with the window focused at release time, which can differ from the press's. The WM's "swallow the release too" rule covers its own shortcuts; should the card tag a release with the press's window instead?
14. **Drag details:** Esc to cancel a move or resize, a minimum visible part of a window moved off-screen, and whether the drag snaps to the screen edges: not in v1 unless asked.
15. **Which drawing commands follow the target:** the design says 0x20–0x2E, but scrolling inside a window is deferred, so the proposal drops 0x2E in GUI mode until the window-aware version; 0x2C and 0x2D aren't drawing into a window.
16. **Expose rectangle limit per part, not per window:** "more than about 4 rectangles for a window → one covering rectangle" is applied to each part separately, since one rectangle can't cover frame and client in their own coordinates.
