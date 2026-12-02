# GUI module (GUI mode, window manager v1, final)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [tasks](../tasks.md) section 17.

The host is Fortuna 7, an ESP32-S3 computer whose OS includes a window manager (WM). The WM and the applications run on the host; the card is the X-server-like part: it keeps the window table, clips drawing to windows, hit-tests the mouse and tells the host what to repaint.

Constraints that shape the design: RAM is scarce (a 640x480 4 bpp framebuffer is ~150 KB on a Pico 2) and SPI (~1.2 MHz) can't send a frame per frame. So **windows own no pixels**: they all share the single framebuffer, as in X11 without backing store. Whatever a window loses when it's covered is gone; the card asks the host to redraw it (Expose) when it shows again.

## Modes

- The card has four modes: terminal (serial), graphics with single buffer, graphics with double buffer (mostly for games), and **GUI mode**: single buffer plus the window table. The mode-switch command (0x01) gets a GUI value, with a resolution like the others.
- Entering GUI mode creates **window 0, the root**: full screen, insets 0, filled with its background color, with one Expose sent for it. The focus starts on it. **The WM owns window 0**: it draws the desktop and gets its events.
- Any mode switch, including leaving GUI mode or switching GUI mode to another resolution, destroys every window.
- In graphics mode (single or double buffer) the whole screen counts as window 0 for events: keyboard and mouse events say window 0, part client, in screen coordinates, and window 0's motion switch (0x96) turns motion events on or off. No other window exists there.

## Windows

- A flat list, no subwindows. Each window is a **top-level window** or a **popup** (a flag). Popups aren't managed by the WM (no decorations, no zones) and always stack above normal windows. One flag bit is reserved for "always on top" (version 2).
- **IDs are chosen by the host** (16 bits; 0 is the root). The host should not reuse an ID right away, since events for the old window may still be on their way. When a window is destroyed, the card also drops its events still in the queue.
- **Create = the window appears on screen; destroy = it disappears.** There is no separate map/unmap: a hidden (minimized) window is a destroyed one, recreated when shown.
- Per-window state: id, rectangle (the outer one, frame included), stacking position, background color, flags (popup, motion events, reserved always-on-top), frame insets, zone set.
- **Stacking:** a new window goes on top of its layer (normal windows or popups). There is no restack command: **set focus raises** the window, and a click raises and focuses it, so windows sink as others come up. The root stays at the bottom. Creating a window doesn't change the focus: the WM sends set focus if it wants to.
- **Background color 255 = none:** the card doesn't fill exposed areas, for windows that repaint everything they're asked to.
- **Maximum windows:** a compile-time parameter (`FORTUNA_GUI_MAX_WINDOWS`, e.g. 32, root included), reported by the info query. The host checks before creating. A create that doesn't fit, or whose ID is in use, is read in full, dropped and logged, like uploads.
- The root can't be destroyed, configured, or given insets or zones: those commands are dropped and logged for window 0.

### Automatic placement (for now)

- Create with x = y = -32768 means "place it for me". The card cascades from the top-left: the first window at (step, step), each next one a step down and right (step = `FORTUNA_GUI_CASCADE_STEP`, e.g. 24 px); when a window would leave the screen, the cascade starts again at the top-left.
- w = h = 0 means a default size: half the screen in each direction.
- When the card chose the position or the size, it sends a "configured" event with the final geometry. WM-driven placement is for later.

## Frame, client, insets, targets

- Each window has **insets** (top, left, bottom, right), set by the WM. They split the window into a **frame** (the ring the WM draws its decorations into) and a **client area** (the application's). The card never draws decorations itself. Popups and borderless windows have insets of 0 (insets on a popup are dropped and logged). Insets larger than the window leave an empty client area.
- **Set target (window, client | frame):** the drawing commands 0x20–0x2B then draw into that part. Client coordinates have (0, 0) at the client area's top-left, frame coordinates at the window's outer corner. Drawing is clipped to that part and to the parts of it not covered by other windows. Target window 0 is the root (its client area is the whole screen). The frame part is the window minus its client area, so frame drawing never touches the client.
- Entering GUI mode targets the root's client area. Setting a target that doesn't exist, or destroying the current target window, leaves no target: drawing commands are then read, dropped and logged until a new target is set.
- **The card does all the clipping**, from window positions and stacking. The framebuffer gets a clip rectangle (today primitives clip only to the screen bounds), checked in `fb_set_pixel` / `fb_hline`. A target whose visible area is several rectangles runs each command once per rectangle, skipping rectangles the command's bounding box doesn't touch.
- Visible regions are lists of rectangles (X11-style YX-banded), computed on demand into a static scratch buffer (e.g. 64 rectangles). If more are needed, they are merged conservatively, never adding area that belongs to another window: a few visible pixels may then go undrawn until the window's next Expose (accepted, see [CORNER_CASES.md](../CORNER_CASES.md)).
- **Scroll (0x2E) is dropped and logged in GUI mode** until the window-aware version (deferred).

## Zones

- The WM defines **zones** on the frame: rectangles, each with an action: move, resize (which edge or corner), or button N.
- Zones live in **zone sets**: `FORTUNA_GUI_ZONE_SETS` sets (8) of up to `FORTUNA_GUI_MAX_ZONES` zones (16). The WM defines a set once per window style (normal, dialog, tool window) and points each window at one. New normal windows use set 0; popups and the root have none. Redefining a set applies at once to every window using it.
- A zone is given by two corners in frame coordinates, each coordinate anchored on its own: start (x1, y1) ≥ 0 counts from the left/top and < 0 from the right/bottom; end (x2, y2), exclusive, > 0 counts from the left/top and ≤ 0 from the right/bottom (0 = the edge). So zones stay correct when a window resizes, and can stretch (a title bar up to the buttons). Example on a window with a 20 px title bar and a 4 px border: title bar = (4, 4)–(-44, 24), close button = (-24, 4)–(-4, 24), bottom-right corner = (-8, -8)–(0, 0).
- Zones are checked in list order and the first match wins. A zone that resolves to empty on a tiny window is ignored. Zones apply only to left-button presses in the frame; the client area always wins.

## Input and focus

- **Every event goes to the host's WM first.** The card tags each event with its window: keyboard events with the focused window; mouse events with the hit-tested window and part, in that part's coordinates. The WM handles, forwards or drops it. So the card has no key grabs: Alt+Tab and other shortcuts are WM logic.
  - Note for the client library docs: if the WM swallows a key press it must swallow the release too, and applications should read the modifier bits every event carries rather than track modifier keys themselves.
- **Key releases** are tagged with the window their press went to, even if the focus moved meanwhile (the card remembers the window of each key held, up to the keyboard's 6), so no window misses a release.
- **Press of a mouse button** (left, right or middle): the card hit-tests, topmost window first. It **raises and focuses** the window pressed and sends "focus changed" if the focus moved. In the client area, the press goes out as a mouse-button event in client coordinates. In the frame, a left-button press is checked against the window's zones:
  - **move:** the card drags the window itself at 60 Hz, copying its pixels (see Move below), and sends "configured" on release;
  - **resize** (an edge or a corner): the card draws a rubber-band outline as a video overlay (like `box_overlay`, never touching the framebuffer) and sends "resize requested" with the outline's rectangle (x, y, w, h) on release; the host decides and sends configure. The outline never gets smaller than the insets plus one client pixel;
  - **button N:** "frame button N" at the press and at the release, the release saying whether the pointer is still inside the zone; the WM draws the pressed look and acts only on a release inside (minimize, maximize, close…).
  - Presses in the frame that hit no zone, and right or middle presses there, go out as mouse-button events in frame coordinates (e.g. for a window menu).
  - While the card drags or resizes, it sends no mouse events. **Esc cancels** the drag (the window goes back) or the resize (the outline goes away); no event is sent. No snapping, and no limit on dragging off-screen beyond the pointer staying on screen (so the grabbed point stays visible).
- **Wheel** notches go to the window under the pointer, without raising or focusing it.
- **Implicit pointer grab:** while a mouse button is held, mouse events keep going to the window and part where it was pressed, with coordinates relative to it (they can be negative or past its size).
- **Mouse motion** is enabled per window, by a flag at create or command 0x96, which replaces the old global switch 0xF1 (in graphics mode, 0x96 on window 0). Off by default. Coordinates are relative to the part the pointer is in (or the grab's part).
- **Set focus (id):** WM command; it **always raises** the window too.
- **Focus when the focused window is destroyed:** the card gives it to the topmost remaining normal window (skipping popups), else window 0, and sends "focus changed".

## Window changes and exposure

- **Configure (id, x, y, w, h)** is the WM's command to move or resize. Maximize, minimize, close and placement policy are host-side, built on configure, destroy, create and set focus. The card sends no "configured" back: the WM knows what it asked for.
- **Move (same size):** the card copies the window's visible pixels to the new place (an overlapping copy inside one buffer, like `fb_scroll`'s handling of direction and odd x offsets), then exposes only the moved window's parts that were covered before and are visible now, plus what it uncovered in the windows beneath.
- **Resize (any size change), insets change:** the whole window is exposed, frame and client.
- **Create, destroy, raise:** exposes what becomes visible (all of a new window; under a destroyed one, whatever it uncovers; for a raised one, its parts that were covered).
- **Exposure:** for each newly visible area, the card fills it with the window's background (unless it's none), then queues Expose events: window, part (client or frame), rectangle in that part's coordinates, and how many rectangles are still to come for that window (like X11's count; 0 = last). A part that would need more than `FORTUNA_GUI_EXPOSE_RECTS` rectangles (4) gets one rectangle covering its whole exposed area instead.
- **An Expose is never lost:** when the event queue is full, the card drops the oldest event that isn't an Expose. If the queue holds only Exposes, the queued Exposes of the window being exposed are replaced by one whole-part Expose for each of its parts.
- **Event queue:** a byte ring, events stored back to back, `FORTUNA_EVENT_QUEUE_BYTES` (CMake, 8 KB by default), in every mode: about 600–1300 events depending on their mix. It replaces the 64 fixed-size entries.

## Demo

The demo's GUI section (0xF0) is replaced by a desktop that uses this protocol, and it grows with every task of section 17, so each step can be seen on the Pico, the SDL emulator and wasm without a host:

- The page is a **built-in host**: a small WM plus a few applications running on the card. It builds its commands with the client library (`fc_*`), feeds the bytes to the card's own command dispatcher as if they came over SPI, and reads its events back from the event queue. So it exercises the real bytes, dispatcher, window table and events.
- It needs an entry point in the comm module for command bytes coming from inside the card (to be proposed in task 17.2) and the client library linked into the firmware.
- The old page's look (bevelled white windows on a dark green desktop) can be kept, drawn through commands now.
- Its API-reference pages for the GUI commands and events are written at the end (task 17.11), except the existing event pages, which follow the new event format at once (task 17.1).

## Proposed protocol (needs Andre's approval)

Not in [protocol.md](../protocol.md) yet: it moves there once approved (task 17.1). Conventions as in protocol.md: little endian, signed 16-bit coordinates, unsigned 16-bit sizes, color byte with 255 = none, and every command read in full even when it is dropped (logged, no event). No application uses the old protocol, so it changes where needed; the protocol version goes up by one.

### Mode switch (0x01) and info query (0x00)

- Mode-switch byte, upper 4 bits: **3 = GUI mode** (single buffer), with any resolution offered for single buffer (same resolution capabilities). Double buffer isn't available in GUI mode.
- Info response: the "current mode" byte can now say 3; one new field at the end, **maximum windows** (1 byte, root included; 0 = this card has no GUI mode): 20 bytes of fields.

### Commands (0x90–0x98)

Taken from the reserved range 0x90–0xEF (0x80–0x8F stays with surfaces). Outside GUI mode, all of them except 0x96 are read, dropped and logged; 0x96 works in graphics mode for window 0 only. In terminal mode all are dropped, as today.

| Opcode | Command | Parameters |
| --- | --- | --- |
| 0x90 | Create window | id (16 bits), x, y (signed 16 bits; x = y = -32768: placed by the card), width, height (16 bits; both 0: default size), background color (255 = none), flags (1 byte), insets top, left, bottom, right (16 bits each) |
| 0x91 | Destroy window | id |
| 0x92 | Configure | id, x, y, width, height |
| 0x93 | Set focus | id (raises it too) |
| 0x94 | Set target | id, part (1 byte: 0 = client, 1 = frame) |
| 0x95 | Set insets | id, top, left, bottom, right (16 bits each) |
| 0x96 | Motion events | id, on (1 byte: 0 = off, other = on); replaces 0xF1 |
| 0x97 | Define zone set | set (1 byte, 0–7), count (1 byte, up to 16), then each zone: x1, y1, x2, y2 (signed 16 bits), action (1 byte) |
| 0x98 | Window zone set | id, set (1 byte; 255 = none) |

- **0xF1 is removed** (becomes reserved): 0x96 does its job.
- Create flags: bit 0 popup, bit 1 motion events, bit 2 always on top (reserved for version 2: must be 0), bits 3–7 reserved. A reserved bit set drops the create (logged), like the advanced image's options.
- Create is dropped when: the id is 0 or in use, the table is full, only one of width and height is 0, a popup has insets.
- Zone actions: 1 = move; resize 2 = top, 3 = bottom, 4 = left, 5 = right, 6 = top-left, 7 = top-right, 8 = bottom-left, 9 = bottom-right; 0x80 + N = button N (0–127); others reserved (the zone set is dropped).
- Drawing commands in GUI mode: 0x20–0x2B draw into the target part (0x20 clear fills the part's visible area). 0x2C waits for the VSync, as with a single buffer. 0x2D works as before. 0x2E is dropped.

### Events

New format for **every** event, in every mode: the first byte is the **type** (0–254; 255 is never used, so an event never starts with 0xFF), the second the **flags**: bit 4 pressed (1) / released (0), bits 3..0 modifiers (bit 0 Shift, bit 1 Ctrl, bit 2 Alt, bit 3 Super), bits 7..5 reserved (0). Keyboard and mouse events always carry their window (window 0, part client, outside GUI mode), so layouts don't depend on the mode.

| Type | Event | Layout after type and flags | Size |
| --- | --- | --- | --- |
| 0 | Keyboard | window (16 bits), key code, character (1–4 bytes UTF-8, a zero byte for none) | 6–9 bytes |
| 1 | Mouse button | window, part (0 = client, 1 = frame), button, X, Y (signed, in the part's coordinates) | 10 bytes |
| 2 | Mouse motion | window, part, X, Y (signed, in the part's coordinates), relative X, Y (signed), buttons (1 byte) | 14 bytes |
| 3 | Info response | the info fields (20 bytes) | 22 bytes |
| 4 | Echo | the byte sent with 0xF3 | 3 bytes |
| 5 | Expose | window, part, X, Y (signed), width, height, count (1 byte: Exposes still to come for this window, 0 = last) | 14 bytes |
| 6 | Configured | window, X, Y (signed), width, height: the geometry the card chose (automatic placement, move by drag) | 12 bytes |
| 7 | Resize requested | window, X, Y, width, height: the rubber band's rectangle at release | 12 bytes |
| 8 | Frame button | window, button N (1 byte), inside (1 byte: 1 = released inside the zone; 1 at the press); flags bit 4 = pressed / released | 6 bytes |
| 9 | Focus changed | window (the new focus), previous window | 6 bytes |
| 10–254 | Reserved | | |

## Memory (estimates)

- Window table: about 32 bytes per window, ~1 KB for 32.
- Zone sets: 8 x 16 zones x 9 bytes, ~1.2 KB.
- Visible-region scratch: 64 rectangles x 8 bytes, 512 bytes.
- Event queue: 8 KB byte ring (was 64 x 21 bytes, ~1.3 KB).
- Keys held: 6 x (key code, window), a few bytes.

## Deferred to later versions

Not designed yet:

- Save-under for menus and popups.
- Always on top (flag bit 2 reserved).
- Scrolling inside a window: a window-aware 0x2E, exposing areas copied from covered parts.
- Enter/leave events.
- Mouse cursor shapes.
- WM-driven placement.
- WM helpers: "keep on top", manual maximize.
- Lowering a window (restack): set focus covers raising; add it if a WM needs it.

## Open questions

None left after the 2026-12-02 interview; the protocol above still needs Andre's approval before it goes into protocol.md.
