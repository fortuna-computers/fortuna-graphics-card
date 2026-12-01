# Fortuna Graphics Card - Version 1 Tasks

Features to develop for version 1, grouped by module. Virtual modules are implemented per platform (visual emulator, test emulator, Pico 2, WebAssembly); final modules are shared code. Andre decides the development order. Sections whose tasks are all done move to [tasks-done.md](tasks-done.md).

Numbering: tasks are referred to as `section.item` (e.g. 6.4 = framebuffer resolutions and allocation). Numbers are stable IDs: new tasks are appended at the end of their section and removed tasks keep their number (marked ~~struck~~), so references in commits and notes stay valid. A section keeps its number when it moves to the done file.

## Final modules

### 7. Fonts — [requirements](modules/fonts.md)

- [x] 7.1 In-memory character format
- [x] 7.2 Text drawing: colors, transparent background, single line
- [x] 7.3 Unicode range lookup and replacement character
- [x] 7.4 Built-in fonts: 7x14, 8x16 (slots 0-7)
- [x] 7.5 FVF loader
- [x] 7.6 Font slot upload and delete
- [x] 7.7 Draw missing chars on Fortuna font
- [x] 7.8 Add a very small font (tiny5 6x9, Tiny5 Mono)

## 13. Other, bugs

- [x] 13.1 All tools should have the defaults for card and not the emulator (no TCP by default)
- [x] 13.2 Add documentation for pinout
- [x] 13.3 Erratic cursor movement
- [x] 13.4 Neither bold option is good
- [x] 13.5 Organize Pico main (read pins at init, etc)
- [ ] 13.6 Create main page, add user documentation

## 14. Support for 16:9 — [requirements](modules/output.md)

The new resolutions (14.3, 14.4) don't depend on DDC (14.1, 14.2).

- [ ] 14.1 Connect to DDC: VGA pins 12 (SDA) and 15 (SCL) to an I²C pair on the Pico, pull-ups, +5 V on pin 9
- [ ] 14.2 Read EDID (I²C address 0x50) and find the monitor's aspect ratio
- [x] 14.3 New 16:9 resolutions, native mode (16:9 signal, full width)
- [x] 14.4 New 16:9 resolutions, pillar mode (4:3 picture centered on a 16:9 signal, black bars on the sides)

## 15 - Support for surfaces (subframebuffers) - ?

## 16 - 3D graphics

## 17 - GUI support (version 2) - to be defined
