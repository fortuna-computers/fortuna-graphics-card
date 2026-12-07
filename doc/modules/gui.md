# GUI module (GUI mode, window manager v1, final)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [tasks](../tasks.md) section 17.

The host is Fortuna 7, an ESP32-S3 computer whose OS includes a window manager (WM). The WM and the applications run on the host; the card is the X-server-like part: it keeps the window table, clips drawing to windows, hit-tests the mouse and tells the host what to repaint.

Constraints that shape the design: RAM is scarce (a 640x480 4 bpp framebuffer is ~150 KB on a Pico 2) and SPI (~1.2 MHz) can't send a frame per frame. So **windows own no pixels**: they all share the single framebuffer, as in X11 without backing store. Whatever a window loses when it's covered is gone; the card asks the host to redraw it (Expose) when it shows again.

## Modes

- The card has four modes: terminal (serial), graphics with single buffer, graphics with double buffer (mostly for games), and **GUI mode**: single buffer plus the window table. The mode-switch command (0x01) gets a GUI value, with a resolution like the others.
- Entering GUI mode creates **window 0, the root**: full screen, insets 0, filled with its background color (black, color 0; no command changes it), with one Expose sent for it. The focus starts on it. **The WM owns window 0**: it draws the desktop and gets its events.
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
- When the card chose the position or the size, it sends a "configured" event with the final geometry, before the window's Exposes (so the host knows the size it paints for). WM-driven placement is for later.
- The cascade is a running position, not a search for free space: windows given a position and destroys don't move it, popups placed by the card take the next place too, and it starts again at (step, step) on every entry into GUI mode. Only x = y = -32768 asks for placement; one of them alone is an ordinary position. A window too large to fit even at (step, step) goes there and runs off the screen (CORNER_CASES). Done in task 17.5.

## Frame, client, insets, targets

- Each window has **insets** (top, left, bottom, right), set by the WM. They split the window into a **frame** (the ring the WM draws its decorations into) and a **client area** (the application's). The card never draws decorations itself. Popups and borderless windows have insets of 0 (insets on a popup are dropped and logged). Insets larger than the window leave an empty client area.
- **Set target (window, client | frame):** the drawing commands 0x20–0x2B then draw into that part. Client coordinates have (0, 0) at the client area's top-left, frame coordinates at the window's outer corner. Drawing is clipped to that part and to the parts of it not covered by other windows. Target window 0 is the root (its client area is the whole screen; its frame is empty, so drawing into it is accepted and touches nothing). The frame part is the window minus its client area, so frame drawing never touches the client.
- **Set clip (x, y, w, h)** (0x9A, task 17.12, asked for by Fortuna 7's widget library, so each widget stays inside its own rectangle): drawing into the target is further clipped to this rectangle, in the part's coordinates. The card narrows the area the target's visible region is computed within (window ∩ clip rectangle, `update_clip` in `src/gui/windows.c`), so nothing else changes: the pixel writers cut everything, half glyphs included. Set target clears it (also onto the same target), as do destroying the target and a mode switch: a client's clip never leaks into the WM's or another client's drawing. Exposes, background fills and hit-testing ignore it. In graphics mode the same command clips the screen (one framebuffer box) until the next mode switch.
- Entering GUI mode targets the root's client area. Setting a target that doesn't exist, or destroying the current target window, leaves no target: drawing commands are then read, dropped and logged until a new target is set.
- **The card does all the clipping**, from window positions and stacking. The framebuffer clips to a region (`fb_set_clip`: the target part's visible rectangles plus the part's origin), checked by its pixel writers (`fb_set_pixel`, `fb_hline`, `fb_draw_packed`), so every command, streamed text and raw pixels included, runs once, unchanged (Andre's choice in task 17.3, over one clip rectangle and a re-run per rectangle).
- Visible regions (`src/gui/region.c`) are lists of disjoint rectangles, at most 64 (`GUI_REGION_BOXES`), computed when the windows or the target change: the window's rectangle minus every window above it. If cutting needs more, neighbours sharing an edge are merged; if that's not enough, the smallest rectangles are dropped, never adding area that belongs to another window: a few visible pixels may then go undrawn until the window's next Expose (accepted, see [CORNER_CASES.md](../CORNER_CASES.md)).
- **Scroll (0x2E) is dropped and logged in GUI mode** until the window-aware version (deferred).

## Zones

- The WM defines **zones** on the frame: rectangles, each with an action: move, resize (which edge or corner), or button N.
- Zones live in **zone sets**: `FORTUNA_GUI_ZONE_SETS` sets (8) of up to `FORTUNA_GUI_MAX_ZONES` zones (16). The WM defines a set once per window style (normal, dialog, tool window) and points each window at one. New normal windows use set 0; popups and the root have none. Redefining a set applies at once to every window using it.
- A zone is given by two corners in frame coordinates, each coordinate anchored on its own: start (x1, y1) ≥ 0 counts from the left/top and < 0 from the right/bottom; end (x2, y2), exclusive, > 0 counts from the left/top and ≤ 0 from the right/bottom (0 = the edge). So zones stay correct when a window resizes, and can stretch (a title bar up to the buttons). Example on a window with a 20 px title bar and a 4 px border: title bar = (4, 4)–(-44, 24), close button = (-24, 4)–(-4, 24), bottom-right corner = (-8, -8)–(0, 0).
- Zones are checked in list order and the first match wins. A zone that resolves to empty on a tiny window is ignored. Zones apply only to left-button presses in the frame; the client area wins, except within the grab width along a framed edge (below).
- **Grab width inside** (`FORTUNA_GUI_GRAB_INSIDE`, CMake, 5 px; Andre, task 17.10): thin borders are easy to grab without drawing them wider. A left press with no button held in a client area within 5 px of an edge that has a frame counts as a press on the frame pixel just beyond that edge when a zone is there (a corner first, then either edge alone): raise, focus, zone action, frame coordinates. With no zone there it is an ordinary client press, so the application loses left presses only along edges with zones. Nothing outside the window grabs it. Right and middle presses, motion and the wheel ignore it. Card-wide, not in the protocol (Andre: a constant, inward rather than outward). Code: `gui_edge_zone` in `src/gui/windows.c`, used by `button_target` in `src/comm/input_events.c`.
- Zone sets are emptied on entering GUI mode; window zone set (0x98) is dropped for the root and popups (Andre, task 17.8).
- A frame button's release is checked against the zone as it was at the press, on the window's frame as it is at the release (a resize moves an anchored zone; a window that lost its frame is "outside"; a destroyed window's release is dropped). While the left button holds it, the implicit grab works as usual: motion and other buttons go to the frame as mouse events (Andre, task 17.8).
- **Move (task 17.9):** `src/comm/drag.{h,c}`. The press raises and focuses the window as usual; the window follows the pointer, moved (pixels copied, `gui_configure`) at most once per VSync from the card's loop (`drag_step` in `comm_core_run`, also while the demo runs); the first move waits for the VSync after the press. At the left release: "configured" only if the window ends elsewhere than it started (Andre), sent before the last move's Exposes. Esc cancels (window back, Esc's press and release swallowed, nothing sent). No mouse events (motion, buttons, wheel) from the press until every button is up. A window destroyed meanwhile ends the drag quietly; a configure by the WM meanwhile keeps the drag going from the pointer with the new size. The demo leaves Esc to the card while it drags (`comm_local_dragging`, Andre).
- **Resize (task 17.10):** `src/comm/resize.{h,c}`, the band in `src/framebuffer/band.{h,c}`. The press raises and focuses the window as usual; the band (1 px, each pixel inverted, 15 - c, Andre) shows around the window at once and follows the pointer: the dragged edges move by the pointer's travel from where they were at the press, the others are the window's as it is now (a WM configure meanwhile moves them; CORNER_CASES); a left or top edge stops where the band would get smaller than the insets plus one client pixel. The band is a video overlay (drawn on row copies like the pointer, taken whole once per frame through a seqlock: Core 0 writes it, the video reads it), so the window and the framebuffer never change during the resize. At the left release: "resize requested" with the band's rectangle, or nothing (logged) when it is the window's own (Andre). Esc cancels (band gone, Esc swallowed, nothing sent). No mouse events from the press until every button is up. The window destroyed or GUI mode left meanwhile ends it quietly (`resize_step`, run in every mode). The demo's WM grants the request but keeps windows at least 120x60.
- **Racing the beam (Andre's idea, after tearing on the Pico):** a move waits until the video is below the rows it touches, the old and new rectangles together (`output_scan_row`), still once per VSync; when those rows reach the screen's bottom, it waits for the blanking. The copy, the fills and the repaint then have until the video comes back to those rows, nearly a whole frame (525 lines minus the band's height at 640x480) instead of the blanking (45 lines) plus the rows above the window. The release and Esc move at once. In the demo, its next frame (the WM's repaint) waits with the move (`drag_ready`), so both are drawn in the same pass. A host's repaint over SPI comes a round trip later and isn't timed; a host can use the VSync pin.
- Code: `src/gui/zones.{h,c}` (sets, anchored resolution, first match), `gui_set_zone_set` and `gui_frame_zone` in the window table, frame-button routing in `src/comm/input_events.c`, 0x97/0x98 in `src/comm/gui_commands.c`. Done in task 17.8.

## Input and focus

- **Every event goes to the host's WM first.** The card tags each event with its window: keyboard events with the focused window; mouse events with the hit-tested window and part, in that part's coordinates. The WM handles, forwards or drops it. So the card has no key grabs: Alt+Tab and other shortcuts are WM logic.
  - Note for the client library docs: if the WM swallows a key press it must swallow the release too, and applications should read the modifier bits every event carries rather than track modifier keys themselves.
- **Key releases** are tagged with the window their press went to, even if the focus moved meanwhile (the card remembers the window of each key held, up to 16: the keyboard's 6 plus the 8 modifiers, with room), so no window misses a release. If that window was destroyed meanwhile, the release is dropped and logged (CORNER_CASES).
- **Press of a mouse button** (left, right or middle) with no other button held: the card hit-tests, topmost window first. It **raises and focuses** the window pressed and sends "focus changed" if the focus moved, then the Exposes of what the raise uncovered, then the button event. **A popup is only raised** (within the popup layer): the focus stays where it was, so the application under a menu keeps its keys (Andre, task 17.7); set focus can still give a popup the focus. A press on the root focuses it. In the client area, the press goes out as a mouse-button event in client coordinates. In the frame, a left-button press is checked against the window's zones:
  - **move:** the card drags the window itself at 60 Hz, copying its pixels (see Move below), and sends "configured" on release;
  - **resize** (an edge or a corner): the card draws a rubber-band outline as a video overlay (like `box_overlay`, never touching the framebuffer) and sends "resize requested" with the outline's rectangle (x, y, w, h) on release; the host decides and sends configure. The outline never gets smaller than the insets plus one client pixel;
  - **button N:** "frame button N" at the press and at the release, the release saying whether the pointer is still inside the zone; the WM draws the pressed look and acts only on a release inside (minimize, maximize, close…).
  - Presses in the frame that hit no zone, and right or middle presses there, go out as mouse-button events in frame coordinates (e.g. for a window menu).
  - While the card drags or resizes, it sends no mouse events. **Esc cancels** the drag (the window goes back) or the resize (the outline goes away); no event is sent. No snapping, and no limit on dragging off-screen beyond the pointer staying on screen (so the grabbed point stays visible).
- **Double click** (task 17.13): flags bit 5 on the second press of the same button within 400 ms (24 VSyncs) and 4 px of the first, on the same window and part; the press after it starts over. Only presses sent as mouse-button events count (not frame buttons, moves or resizes), so a double click on a title bar that is a move zone is not reported. Timed in `src/comm/input_events.c` with the VSync count, when core 0 turns the input into events. Graphics mode too (window 0).
- **Wheel** notches go to the window under the pointer, without raising or focusing it, also while a button is held (Andre, task 17.7).
- **Implicit pointer grab:** while a mouse button is held, mouse events keep going to the window and part where it was pressed, with coordinates relative to it (they can be negative or past its size). Other buttons pressed meanwhile go there too, without a hit-test, raise or focus change; the grab ends when every button is up (Andre, task 17.7). If the grab's window is destroyed, its events are dropped (logged) until every button is up (CORNER_CASES).
- **Mouse motion** is enabled per window, by a flag at create or command 0x96, which replaces the old global switch 0xF1 (in graphics mode, 0x96 on window 0; in GUI mode, 0x96 on window 0 is the root's). Off by default. Coordinates are relative to the part the pointer is in (or the grab's part). Motions waiting together are merged only while they stay over the same window and part.
- **Set focus (id):** WM command; it **always raises** the window too, and sends "focus changed" when the focus moves (Andre, task 17.7: every focus move is reported, so a WM handles focus in one place). Window 0 can be focused (never raised); unknown ids are dropped and logged.
- **Focus when the focused window is destroyed:** the card gives it to the topmost remaining normal window (skipping popups), else window 0, and sends "focus changed", before the Exposes the destroy causes.
- Code: hit-test, focus and raise in the window table (`gui_hit`, `gui_set_focus`, `gui_press` in `src/gui/windows.c`, reported through `GuiReports.focus`); routing (grab, held keys, motion) in `src/comm/input_events.c`. Done in task 17.7.

## Window changes and exposure

- **Configure (id, x, y, w, h)** is the WM's command to move or resize; the window keeps its place in the stack. Maximize, minimize, close and placement policy are host-side, built on configure, destroy, create and set focus. The card sends no "configured" back: the WM knows what it asked for. So configure is always literal (Andre, task 17.6): -32768 is an ordinary position, w or h = 0 drops it (logged), as do the root and an unknown id; the same geometry again is a logged no-op. Popups can be configured.
- **Move (same size):** the card copies the window's pixels that showed before and still show after to the new place (`fb_copy_rects`, `src/framebuffer/scroll.c`: disjoint rectangles copied by one offset inside one buffer, rows and row pieces taken in an order that reads each pixel before it is overwritten; odd x offsets go pixel by pixel), then exposes only the rest of what shows of the moved window (covered or off the screen before), plus what it uncovered in the windows beneath, topmost first, after the moved window. Done in task 17.6.
- **Resize (any size change), insets change:** the whole window is exposed, frame and client. Set insets with the window's current insets changes nothing (no Expose).
- **Create, destroy, raise:** exposes what becomes visible (all of a new window; under a destroyed one, whatever it uncovers; for a raised one, its parts that were covered).
- **Exposure:** for each newly visible area, the card fills it with the window's background (unless it's none), then queues Expose events: window, part (client or frame), rectangle in that part's coordinates, and how many rectangles are still to come for that window (like X11's count; 0 = last), the client area's first, then the frame's. A part that would need more than `GUI_EXPOSE_RECTS` rectangles (4) gets one rectangle covering its whole exposed area instead (only the visible pieces are filled).
- **Set background (0x99, `gui_set_background`):** changes the color later fills use (any window, the root too; 255 = none); nothing is filled or exposed at once (Andre, like X11's XSetWindowBackground). The root starts black on every entry into GUI mode. A WM gives the root its desktop color so that, between the card's fill and its repaint (a round trip over SPI), what shows is close to the desktop, not black (Andre's idea, after seeing black flashes while dragging).
- **An Expose is never lost:** when the event queue is full, the card drops the oldest event that isn't an Expose. Before queuing a window's Exposes, the card checks they fit that way (`events_room`); if they don't, every window's queued Exposes, and the new ones, are replaced by one whole-part Expose for each of its parts. That is at most two per window, about 1 KB for 32 windows, so they always fit (task 17.3: collapsing only the exposed window's Exposes freed nothing when the queue held other windows').
- **Event queue:** a byte ring, events stored back to back, `FORTUNA_EVENT_QUEUE_BYTES` (CMake, 8 KB by default), in every mode: about 600–1300 events depending on their mix. It replaces the 64 fixed-size entries.

## Demo

The demo's GUI section (0xF0) is replaced by a desktop that uses this protocol, and it grows with every task of section 17, so each step can be seen on the Pico, the SDL emulator and wasm without a host:

- The page is a **built-in host**: a small WM plus a few applications running on the card. It builds its commands with the client library (`fc_*`), feeds the bytes to the card's own command dispatcher as if they came over SPI, and reads its events back from the event queue. So it exercises the real bytes, dispatcher, window table and events.
- Its entry point is `src/comm/comm_local.h` (task 17.2): `comm_local_send(bytes, n)` runs whole commands at once through the same dispatcher and command table, reading from that buffer instead of the SPI queue (a command cut off at the end, or anything after a swap, is dropped and logged); `comm_local_event_byte()` returns the next event-stream byte. While the demo runs, the SPI side reads idle and its interrupt line stays off, so the two never mix. The client library is linked into the firmware (the API pages use it too).
- Code: the window table is the final module `src/gui/` (`gui/windows.h`, library `fortuna_gui`), with no byte parsing; `src/comm/gui_commands.c` parses the commands and turns exposures into Expose events, as `images/` and `image_commands.c` do.
- The old page's look (bevelled white windows on a dark green desktop) can be kept, drawn through commands now.
- Its API-reference pages for the GUI commands and events (sections Windows and Window events), and the guides "First window" and "Window manager", came with task 17.11; the existing event pages followed the new event format at once (task 17.1).

## Protocol

Approved on 2026-12-02 and moved to [protocol.md](../protocol.md) (task 17.1, protocol version 2): mode 3 in the mode switch, maximum windows in the info query, commands 0x90–0x98 ([GUI mode](../protocol.md#gui-mode)), 0xF1 removed, and the event format with a type byte, flags byte and window, types 5–9 for Expose and window events ([Events](../protocol.md#events)). Protocol version 3 (2026-12-07, tasks 17.12 and 17.13): set clip (0x9A) and the double-click flag (bit 5).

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
- Scrolling inside a window: a window-aware 0x2E, exposing areas copied from covered parts. Sketch (2026-12-07): scroll the target's visible region within the clip rectangle (0x9A) by (dx, dy); copy only where both source and destination show (as configure's `copy_moved` does for moves), fill the rest with the given color and send Exposes for it (the uncovered strip plus what came from covered parts).
- Enter/leave events.
- Mouse cursor shapes.
- WM-driven placement.
- WM helpers: "keep on top", manual maximize.
- Lowering a window (restack): set focus covers raising; add it if a WM needs it.

## Open questions

None left after the 2026-12-02 interview; the protocol was approved the same day.
