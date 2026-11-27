# Fortuna Graphics Card - Version 1 Features by Module

Features to develop for version 1, grouped by module. Virtual modules are implemented per platform (visual emulator, test emulator, Pico 2, WebAssembly); final modules are shared code. Development order still to be decided.

## Virtual modules

### Communication

- [ ] UART backend: 115200 8N1 default, configurable speeds, FTDI header
- [ ] SPI peripheral, mode 0, clock up to the reported maximum
- [ ] SPI receive queue (8 KB default, CMake parameter)
- [ ] Busy pin at about 75% queue fill
- [ ] Resync pin: discard partial command
- [ ] Interrupt pin while events are pending
- [ ] Bytecode dispatcher for all opcodes
- [ ] Asynchronous event stream with 0xFF idle bytes
- [ ] Event queue (64 default, CMake parameter, oldest dropped)
- [ ] Visual emulator transport: TCP socket, SPI rate limit, interrupt and VSync as messages
- [ ] Test emulator transport: in-process calls
- [ ] WebAssembly transport: calls from the page's JavaScript

### Input

- [ ] Standard event structure (keyboard, mouse button, mouse motion)
- [ ] Pico 2: TinyUSB host through USB hub, keyboard and mouse
- [ ] Hot-plug and connected bits
- [ ] Keyboard LEDs
- [ ] Key repeat (terminal mode only)
- [ ] Mouse pointer movement, kept on screen
- [ ] Keyboard layout tables and dead keys
- [ ] SDL3 input in the visual emulator; emulated input in the test emulator

### Output

- [ ] Output interface: supported resolutions, start, VSync notification, bell
- [ ] Pico 2 VGA: adapt Andre's existing implementation
- [ ] Mouse pointer drawn on top of the framebuffer
- [ ] Visual emulator: SDL3 window, 60 Hz timer, scale parameter, aspect-preserving resize
- [ ] Visual emulator screenshot (Ctrl+Shift+F12)
- [ ] Test emulator: PNG and hex-text capture
- [ ] WebAssembly output
- [ ] Buzzer driving for the audible bell

### Configuration and storage

- [ ] Settings structure with version and checksum
- [ ] Backward-compatible layout, defaults on checksum failure
- [ ] Flash backend (Pico 2), file backend (emulators)
- [ ] Write only on leaving the setup menu, only if changed

### System information

- [ ] Total memory, available memory, largest free block
- [ ] Capabilities: resolutions per buffering, keyboard/mouse, output type, SPI clock

## Final modules

### Framebuffer

- [ ] Pixel and horizontal-line function pointers per format
- [ ] Clipping, signed 16-bit coordinates
- [ ] Primitives: clear, pixel, pixel lists, line, polyline/polygon, circle, rectangle
- [ ] Resolutions and allocation on mode switch
- [ ] Double buffering with swap at VSync
- [ ] Scroll, vertical and horizontal
- [ ] FPS overlay
- [ ] Defragmentation of slot memory

### Fonts

- [ ] In-memory character format
- [ ] Text drawing: colors, transparent background, single line
- [ ] Unicode range lookup and replacement character
- [ ] Built-in fonts: 7x14, 8x16, 4x6 (slots 0-15)
- [ ] FVF loader
- [ ] Font slot upload and delete

### Images

- [ ] FVB loader, RLE decompressed on upload
- [ ] Image slot table: replace, delete, empty-slot handling
- [ ] Draw image
- [ ] Advanced image: flips, rotations, sub-region
- [ ] Raw pixels

### Terminal

- [ ] libvterm integration with damage-based redraw
- [ ] 16 ANSI colors, xterm-16color
- [ ] Cursor: green, block, blinking, shape changes
- [ ] Attributes: inverse, underline, blink, bold, italic, strikethrough
- [ ] Special keys via libvterm
- [ ] Mouse reporting via libvterm
- [ ] Wide characters as replacement character
- [ ] Bell: visual or audible
- [ ] Resize: size reports and size queries
- [ ] Setup menu (Ctrl+F12)
- [ ] tmux and Neovim compatibility tests

## Other deliverables

- [ ] Build system: CMake with one target per platform
- [ ] Test infrastructure: reference images and failure report
- [ ] Host client library: command builders and event parser
- [ ] Demo (0xF0)
- [ ] WebAssembly page: UART field, SPI command dropdown, byte view
- [ ] PC tool: image converter
- [ ] PC tool: font converter
- [ ] PC tool: keyboard layout converter
- [ ] PC tool: terminal sharing tool
- [ ] PC tool: test host
