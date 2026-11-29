# Fortuna Graphics Card - Version 1 Tasks

Features to develop for version 1, grouped by module. Virtual modules are implemented per platform (visual emulator, test emulator, Pico 2, WebAssembly); final modules are shared code. Andre decides the development order.

Numbering: tasks are referred to as `section.item` (e.g. 6.4 = framebuffer resolutions and allocation). Numbers are stable IDs: new tasks are appended at the end of their section and removed tasks keep their number (marked ~~struck~~), so references in commits and notes stay valid.

## Virtual modules

### 1. Communication — [requirements](modules/communication.md)

- [x] 1.1 UART backend: 115200 8N1 default, configurable speeds (setup menu, `comm_uart_set_baud`), FTDI header
- [x] 1.2 SPI peripheral, mode 3, clock up to the reported maximum
- [x] 1.3 SPI receive queue (8 KB default, CMake parameter)
- [x] 1.4 Busy pin at about 75% queue fill
- [x] 1.5 Resync pin: discard partial command
- [x] 1.6 Interrupt pin while events are pending
- [x] 1.7 Bytecode dispatcher for all opcodes
- [x] 1.8 Asynchronous event stream with 0xFF idle bytes
- [x] 1.9 Event queue (64 default, CMake parameter, oldest dropped)
- [x] 1.10 Visual emulator transport: TCP socket, SPI rate limit, interrupt and VSync as messages
- [x] 1.11 Test emulator transport: in-process calls
- [x] 1.12 WebAssembly transport: calls from the page's JavaScript
- [x] 1.13 Skeleton program that runs on a Raspberry Pi, and sends commands via SPI to the Pico

### 2. Input — [requirements](modules/input.md)

- [x] 2.1 Standard event structure (keyboard, mouse button, mouse motion)
- [x] 2.2 Pico 2: TinyUSB host through USB hub, keyboard and mouse
- [x] 2.3 Hot-plug and connected bits
- [x] 2.4 Keyboard LEDs
- [x] 2.5 Key repeat (terminal mode only)
- [x] 2.6 Mouse pointer movement, kept on screen
- [x] 2.7 Keyboard layout tables and dead keys
- [x] 2.8 SDL3 input in the visual emulator; emulated input in the test emulator

### 3. Output — [requirements](modules/output.md)

- [x] 3.1 Output interface: supported resolutions, start, VSync notification, bell
- [x] 3.2 Pico 2 VGA: adapt Andre's existing implementation
- [x] 3.3 Mouse pointer drawn on top of the framebuffer
- [x] 3.4 Visual emulator: SDL3 window, 60 Hz timer, scale parameter, aspect-preserving resize
- [x] 3.5 Visual emulator screenshot (Ctrl+Shift+F12)
- [x] 3.6 Test emulator: PNG and hex-text capture
- [x] 3.7 WebAssembly output
- [x] 3.8 Buzzer driving for the audible bell

### 4. Configuration and storage — [requirements](modules/config-storage.md)

- [x] 4.1 Settings structure with version and checksum
- [x] 4.2 Backward-compatible layout, defaults on checksum failure
- [x] 4.3 Flash backend (Pico 2), file backend (emulators)
- [x] 4.4 Write only on leaving the setup menu, only if changed

### 5. System information — [requirements](modules/system-info.md)

- [x] 5.1 Total memory, available memory, largest free block
- [x] 5.2 Capabilities: resolutions per buffering, keyboard/mouse, output type, SPI clock

## Final modules

### 6. Framebuffer — [requirements](modules/framebuffer.md)

- [x] 6.1 Inline pixel access and horizontal line, pixel format fixed per binary (CMake)
- [x] 6.2 Clipping, signed 16-bit coordinates
- [x] 6.3 Primitives: clear, pixel, pixel lists, line, polyline/polygon, circle, rectangle
- [x] 6.4 Resolutions and allocation on mode switch
- [x] 6.5 Double buffering with swap at VSync
- [x] 6.6 Scroll, vertical and horizontal
- [x] 6.7 FPS overlay
- [x] 6.8 Defragmentation of slot memory

### 7. Fonts — [requirements](modules/fonts.md)

- [x] 7.1 In-memory character format
- [x] 7.2 Text drawing: colors, transparent background, single line
- [x] 7.3 Unicode range lookup and replacement character
- [x] 7.4 Built-in fonts: 7x14, 8x16 (slots 0-7)
- [x] 7.5 FVF loader
- [x] 7.6 Font slot upload and delete
- [ ] 7.7 Draw missing chars on Fortuna font
- [ ] 7.8 Add a very small font

### 8. Images — [requirements](modules/images.md)

- [x] 8.1 FVB loader, RLE decompressed on upload
- [x] 8.2 Image slot table: delete, empty-slot handling (~~replace~~: an occupied slot is rejected, DECISIONS.md)
- [x] 8.3 Draw image
- [x] 8.4 Advanced image: flips, rotations, sub-region
- [x] 8.5 Raw pixels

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

### 10. Build and test infrastructure — [overview](overview.md#implementation)

- [x] 10.1 Build system: CMake with one target per platform
- [x] 10.2 Test infrastructure: reference images and failure report

### 11. Host-facing deliverables — [overview](overview.md#host-client-library), [protocol](protocol.md)

- [x] 11.1 Host client library: command builders and event parser
- [x] 11.2 Demo (0xF0)
- [x] 11.3 WebAssembly page: UART field, SPI command dropdown, byte view
- [ ] 11.4 WebAssembly page: build on the PC (Emscripten) and check by hand: Pins section (busy, interrupt, bytes waiting), half a command then Resync, settings kept across a reload, Bell button, echo

### 12. PC tools — [overview](overview.md#support-tools-pc)

- [x] 12.1 Image converter
- [x] 12.2 Font converter
- [x] 12.3 Keyboard layout converter
- [x] 12.4 Terminal sharing tool
- [x] 12.5 Test host (`tools/fortuna-host`)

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
