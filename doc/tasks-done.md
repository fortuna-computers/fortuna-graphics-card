# Fortuna Graphics Card - Version 1 Tasks, done

Sections of [tasks.md](tasks.md) whose tasks are all done, moved here with their numbers unchanged. Pending sections stay in [tasks.md](tasks.md).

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
- [x] 3.9 Corner dots for the monitor's AUTO adjustment: dark green on each corner pixel that would be black
- [x] 3.10 Edge frame for monitors that miss the corner dots: white on the four screen edges while the setup menu's "Monitor AUTO" item is picked

### 4. Configuration and storage — [requirements](modules/config-storage.md)

- [x] 4.1 Settings structure with version and checksum
- [x] 4.2 Backward-compatible layout, defaults on checksum failure
- [x] 4.3 Flash backend (Pico 2), file backend (emulators)
- [x] 4.4 Write only on leaving the setup menu, only if changed

### 5. System information — [requirements](modules/system-info.md)

- [x] 5.1 Total memory, available memory, largest free block
- [x] 5.2 Capabilities: resolutions per buffering, keyboard/mouse, output type, SPI clock
- [x] 5.3 RAM map on Ctrl+Shift+F12 (both modes)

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
- [x] 7.7 Draw missing chars on Fortuna font
- [x] 7.8 Add a very small font (tiny5 6x9, Tiny5 Mono)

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
- [x] 9.12 Support for copy & paste in naked terminal using the mouse
- [x] 9.13 Insets: vertical and horizontal, cells left empty around the terminal (setup menu, scrolling list)

### 17. GUI mode, window manager v1 — [requirements](modules/gui.md)

The protocol was approved on 2026-12-02 and is in protocol.md (17.1). From 17.2 on, the demo's GUI section is a built-in host (a WM and apps on the card, talking through the protocol) that grows with every task, so each step can be seen on the Pico, the SDL emulator and wasm. Every task that adds a command also adds its client-library builder (and event parser), its test, a step in the skeleton (`tools/fortuna-host`, with its picture in `tests/test_skeleton`) and its wasm `COMMANDS` entry and `EXPORTED_FUNCTIONS`; the demo's API-reference pages for the GUI waited for 17.11, which also reorganized the reference into three levels (sections, functions, pages).

- [x] 17.1 Protocol: the approved proposal moves to protocol.md (version + 1). New event format everywhere (type byte, flags byte, window tag; window 0 outside GUI mode): card, client-library parser, fortuna-host, wasm page, the demo's existing event pages. Event queue as an 8 KB byte ring. 0xF1 removed, motion events per window (0x96, window 0 in graphics mode). Info query's maximum windows
- [x] 17.2 GUI mode in the mode switch: window table with the root (background, one Expose), set target (0x94) on the root, drawing through the target; any mode switch destroys the windows. Demo: the old GUI page is replaced by the built-in host (comm entry point for command bytes from inside the card, client library in the firmware), drawing its desktop on the root and repainting on Expose
- [x] 17.3 Clip rectangle in the framebuffer (`fb_set_pixel` / `fb_hline`). Create and destroy windows (0x90, 0x91) at given positions: popups above normal windows, visible regions (banded rectangles, scratch buffer, conservative merging; CORNER_CASES entry), each command run per visible rectangle, background fill and Expose events (count, one rectangle per part above 4, never lost); destroy drops the window's queued events. Demo: app windows that overlap, opened and closed from the keyboard (done with a clip region in the framebuffer instead of a re-run per rectangle: DECISIONS 2026-12-02)
- [x] 17.4 Frame and client: insets at create and set insets (0x95), set target on the frame, clipping per part. Demo: the WM draws decorations in the frames
- [x] 17.5 Automatic placement (cascade) and default size, "configured" event. Demo: new windows cascade
- [x] 17.6 Configure (0x92): a move copies the visible pixels and exposes only what shows up; a resize exposes the whole window. Demo: keys to move, maximize and restore the focused window
- [x] 17.7 Input in GUI mode: hit-test, events tagged with window and part, a press raises and focuses, "focus changed", set focus (0x93, raises), focus when the focused window goes, implicit grab, wheel to the window under the pointer, key releases to their press's window, per-window motion events (create flag, 0x96), 0x2E dropped in GUI mode. Demo: click to raise and focus, active title bar, Alt+Tab in the WM
- [x] 17.8 Zones: zone sets (0x97, 0x98), anchored corners, first match wins; frame-button events (press, release with "inside"; left button only). Demo: close, maximize and minimize buttons
- [x] 17.9 Move by dragging a move zone: the card drags the window at 60 Hz, "configured" on release, Esc cancels. Demo: drag windows by the title bar
- [x] 17.10 Resize by dragging a resize zone: rubber-band video overlay, "resize requested" (x, y, w, h) on release, Esc cancels. Demo: resize by the borders and corners
- [x] 17.11 Documentation: the demo's API reference for the GUI commands and events (and the landing/menu text), client-library docs for WMs (swallow a key's release with its press, read the modifier bits)
- [x] 17.12 Set clip (0x9A): a clip rectangle on the target part (and on the screen in graphics mode), cleared by set target; for Fortuna 7's widget library
- [x] 17.13 Double-click flag (flags bit 5) on mouse-button presses

## Other deliverables

### 10. Build and test infrastructure — [overview](overview.md#implementation)

- [x] 10.1 Build system: CMake with one target per platform
- [x] 10.2 Test infrastructure: reference images and failure report

### 11. Host-facing deliverables — [overview](overview.md#host-client-library), [protocol](protocol.md)

- [x] 11.1 Host client library: command builders and event parser
- [x] 11.2 Demo (0xF0)
- [x] 11.3 WebAssembly page: UART field, SPI command dropdown, byte view
- [x] 11.4 WebAssembly page: build on the PC (Emscripten) and check by hand: Pins section (busy, interrupt, bytes waiting), half a command then Resync, settings kept across a reload, Bell button, echo

### 12. PC tools — [overview](overview.md#support-tools-pc)

- [x] 12.1 Image converter
- [x] 12.2 Font converter
- [x] 12.3 Keyboard layout converter
- [x] 12.4 Terminal sharing tool
- [x] 12.5 Test host (`tools/fortuna-host`)
