# Fortuna Graphics Card - Version 1 Tasks

Features to develop for version 1, grouped by module. Virtual modules are implemented per platform (visual emulator, test emulator, Pico 2, WebAssembly); final modules are shared code. Andre decides the development order. Sections whose tasks are all done move to [tasks-done.md](tasks-done.md).

Numbering: tasks are referred to as `section.item` (e.g. 6.4 = framebuffer resolutions and allocation). Numbers are stable IDs: new tasks are appended at the end of their section and removed tasks keep their number (marked ~~struck~~), so references in commits and notes stay valid. A section keeps its number when it moves to the done file.

## 13. Other, bugs

- [x] 13.1 All tools should have the defaults for card and not the emulator (no TCP by default)
- [x] 13.2 Add documentation for pinout
- [x] 13.3 Erratic cursor movement
- [x] 13.4 Neither bold option is good
- [x] 13.5 Organize Pico main (read pins at init, etc)
- [ ] 13.6 Create main page, add user documentation

## 14. Support for 16:9 — [requirements](modules/output.md)

The new resolutions (14.3, 14.4) don't depend on DDC (14.1, 14.2).

- [x] 14.1 Connect to DDC: VGA pins 12 (SDA) and 15 (SCL) to an I²C pair on the Pico, pull-ups, +5 V on pin 9
- [x] 14.2 Read EDID (I²C address 0x50) and find the monitor's aspect ratio
- [x] 14.3 New 16:9 resolutions, native mode (16:9 signal, full width)
- [x] 14.4 New 16:9 resolutions, pillar mode (4:3 picture centered on a 16:9 signal, black bars on the sides)
- [x] 14.5 Aspect ratio per monitor: the setup choice saved for up to 12 monitors (EDID maker + product), at the end of the flash block
- [x] 14.6 Tab on the demo menu switches 4:3 / 16:9, not saved

## 15 - Support for surfaces (subframebuffers) - ?

## 16 - 3D graphics

## 17. GUI mode, window manager v1 — [requirements](modules/gui.md)

The protocol was approved on 2026-12-02 and is in protocol.md (17.1). From 17.2 on, the demo's GUI section is a built-in host (a WM and apps on the card, talking through the protocol) that grows with every task, so each step can be seen on the Pico, the SDL emulator and wasm. Every task that adds a command also adds its client-library builder (and event parser), its test, a step in the skeleton (`tools/fortuna-host`, with its picture in `tests/test_skeleton`) and its wasm `COMMANDS` entry and `EXPORTED_FUNCTIONS`; the demo's API-reference pages for the GUI wait for 17.11.

- [x] 17.1 Protocol: the approved proposal moves to protocol.md (version + 1). New event format everywhere (type byte, flags byte, window tag; window 0 outside GUI mode): card, client-library parser, fortuna-host, wasm page, the demo's existing event pages. Event queue as an 8 KB byte ring. 0xF1 removed, motion events per window (0x96, window 0 in graphics mode). Info query's maximum windows
- [x] 17.2 GUI mode in the mode switch: window table with the root (background, one Expose), set target (0x94) on the root, drawing through the target; any mode switch destroys the windows. Demo: the old GUI page is replaced by the built-in host (comm entry point for command bytes from inside the card, client library in the firmware), drawing its desktop on the root and repainting on Expose
- [x] 17.3 Clip rectangle in the framebuffer (`fb_set_pixel` / `fb_hline`). Create and destroy windows (0x90, 0x91) at given positions: popups above normal windows, visible regions (banded rectangles, scratch buffer, conservative merging; CORNER_CASES entry), each command run per visible rectangle, background fill and Expose events (count, one rectangle per part above 4, never lost); destroy drops the window's queued events. Demo: app windows that overlap, opened and closed from the keyboard (done with a clip region in the framebuffer instead of a re-run per rectangle: DECISIONS 2026-12-02)
- [x] 17.4 Frame and client: insets at create and set insets (0x95), set target on the frame, clipping per part. Demo: the WM draws decorations in the frames
- [x] 17.5 Automatic placement (cascade) and default size, "configured" event. Demo: new windows cascade
- [x] 17.6 Configure (0x92): a move copies the visible pixels and exposes only what shows up; a resize exposes the whole window. Demo: keys to move, maximize and restore the focused window
- [x] 17.7 Input in GUI mode: hit-test, events tagged with window and part, a press raises and focuses, "focus changed", set focus (0x93, raises), focus when the focused window goes, implicit grab, wheel to the window under the pointer, key releases to their press's window, per-window motion events (create flag, 0x96), 0x2E dropped in GUI mode. Demo: click to raise and focus, active title bar, Alt+Tab in the WM
- [x] 17.8 Zones: zone sets (0x97, 0x98), anchored corners, first match wins; frame-button events (press, release with "inside"; left button only). Demo: close, maximize and minimize buttons
- [x] 17.9 Move by dragging a move zone: the card drags the window at 60 Hz, "configured" on release, Esc cancels. Demo: drag windows by the title bar
- [ ] 17.10 Resize by dragging a resize zone: rubber-band video overlay, "resize requested" (x, y, w, h) on release, Esc cancels. Demo: resize by the borders and corners
- [ ] 17.11 Documentation: the demo's API reference for the GUI commands and events (and the landing/menu text), client-library docs for WMs (swallow a key's release with its press, read the modifier bits)
