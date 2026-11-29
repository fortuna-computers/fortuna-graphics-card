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
- [ ] 7.7 Draw missing chars on Fortuna font
- [ ] 7.8 Add a very small font

### 9. Terminal — [requirements](modules/terminal.md)

- [x] 9.1 libvterm integration with damage-based redraw
- [x] 9.2 16 ANSI colors, xterm-16color
- [x] 9.3 Cursor: green, block, blinking, shape changes
- [x] 9.4 Attributes: inverse, underline, blink, bold, italic, strikethrough
- [x] 9.5 Special keys via libvterm
- [x] 9.6 Mouse reporting via libvterm
- [x] 9.7 Wide characters as replacement character
- [x] 9.8 Bell: visual or audible
- [x] 9.9 Resize: size reports and size queries (at start, on ESC [ 18 t, and on a font or resolution change)
- [x] 9.10 Setup menu (Ctrl+F12); also: which card color gray (ANSI 8) shows as ("Gray as", Andre, 2026-11-28)
- [x] 9.11 tmux and Neovim compatibility tests
- [ ] 9.12 Support for copy & paste in naked terminal using the mouse

## Other deliverables

### 11. Host-facing deliverables — [overview](overview.md#host-client-library), [protocol](protocol.md)

- [x] 11.1 Host client library: command builders and event parser
- [x] 11.2 Demo (0xF0)
- [x] 11.3 WebAssembly page: UART field, SPI command dropdown, byte view
- [ ] 11.4 WebAssembly page: build on the PC (Emscripten) and check by hand: Pins section (busy, interrupt, bytes waiting), half a command then Resync, settings kept across a reload, Bell button, echo

## 13. Other, bugs

- [ ] 13.1 All tools should have the defaults for card and not the emulator (no TCP by default)
- [ ] 13.2 Add documentation for pinout
- [ ] 13.3 Erratic cursor movement
- [ ] 13.4 Neither bold option is good
- [ ] 13.5 Organize Pico main (read pins at init, etc)

## 14. Support for 16:9 — [requirements](modules/output.md)

The new resolutions (14.3, 14.4) don't depend on DDC (14.1, 14.2).

- [ ] 14.1 Connect to DDC: VGA pins 12 (SDA) and 15 (SCL) to an I²C pair on the Pico, pull-ups, +5 V on pin 9
- [ ] 14.2 Read EDID (I²C address 0x50) and find the monitor's aspect ratio
- [ ] 14.3 New 16:9 resolutions, native mode (16:9 signal, full width)
- [ ] 14.4 New 16:9 resolutions, pillar mode (4:3 picture centered on a 16:9 signal, black bars on the sides)

## 15 - Support for surfaces (subframebuffers)
