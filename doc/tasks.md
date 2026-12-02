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

The protocol in gui.md is a proposal: 17.2 needs Andre's approval first. Every task that adds a command also adds its client-library builder (and event parser), its test, a step in the skeleton (`tools/fortuna-host`, with its picture in `tests/test_skeleton`), its wasm `COMMANDS` entry and `EXPORTED_FUNCTIONS`, and its page in the demo's API reference.

- [ ] 17.1 Framebuffer clip rectangle, checked in `fb_set_pixel` / `fb_hline` (default = the screen); tests draw every primitive clipped
- [ ] 17.2 Protocol: the approved proposal moves to protocol.md; info query's maximum windows and protocol version; event queue grown to 1024 events (storage per gui.md's open question); client-library parsers for Expose, window events and the GUI-mode tags
- [ ] 17.3 GUI mode in the mode switch: window table with the root (background, one Expose), set target (0x95) on the root, drawing through the target; any mode switch destroys the windows
- [ ] 17.4 Create and destroy windows (0x90, 0x91) at given positions: popups above normal windows, visible regions (banded rectangles, scratch buffer, conservative merging), each command run per visible rectangle, background fill and Expose events (count, one rectangle above the limit, never lost); destroy drops the window's queued events
- [ ] 17.5 Frame and client: insets at create and set insets (0x96), set target on the frame, clipping per part
- [ ] 17.6 Automatic placement (cascade) and default size, "configured" event
- [ ] 17.7 Configure (0x92): move copies the visible pixels and exposes only what shows up; resize exposes the whole window. Restack (0x93) with exposure
- [ ] 17.8 Input in GUI mode: hit-test, events tagged with window and part, click raises and focuses, "focus changed", set focus (0x94), focus when the focused window goes, implicit grab, wheel to the window under the pointer, per-window motion events (create flag, 0x97), 0xF1 and 0x2E dropped in GUI mode
- [ ] 17.9 Zones: zone sets (0x98, 0x99), anchored corners, first match wins; frame-button events (press and release)
- [ ] 17.10 Move by dragging a move zone: the card drags the window at 60 Hz, "configured" on release
- [ ] 17.11 Resize by dragging a resize zone: rubber-band video overlay, "resize requested" on release
- [ ] 17.12 Sample window manager in `fortuna-host` (decorations, zones, close / maximize / minimize, Alt+Tab) to check the whole flow on the emulator and the Pico; client-library docs for WMs (swallow a key's release with its press, read the modifier bits)
