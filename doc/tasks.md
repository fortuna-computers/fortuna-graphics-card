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
- [x] 13.7 Screenshot read-back for the host (0x03 start, 0x04 next, chunk events; asked for by Ace of Clubs)
- [x] 13.8 Double-buffered windows in GUI mode (0x9B double buffer, 0x9C swap window; asked for by Ace of Clubs' game library)
- [x] 13.9 "Frame shown" events after swaps (0x9D frame events, event 11), for 60 fps pacing without an echo
- [x] 13.10 Scroll (0x2E) in GUI mode: the target part within the clip rectangle, back buffers too
- [x] 13.11 Frame-budget figures measured on the Pico 2 (`make BENCH=1`, doc/performance.md)
- [x] 13.12 Setup menu in graphics and GUI mode (Ctrl+F12: aspect ratio, keyboard layout), event 12 "aspect ratio changed" (protocol version 7)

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
