# Fortuna Graphics Card

## Overview

Fortuna is a generic graphics card built on a microcontroller. The code is modular: the same core runs, with small changes, on several microcontrollers (e.g. Pico 2) and on the PC as an emulator of the card (using SDL3).

Architecture principle: keep the platform-independent core separate from the hardware-specific parts (video output, input, communication, storage, system info).

## Modules

### 1. Framebuffer (core)

- Binary data array that receives drawing commands.
- Version 1: 4 bits per pixel (16 colors). Future: 8 bits per pixel.
- Resolutions: up to 640x480; also 640x240 and 320x240.
- Memory: 640x480 at 4 bpp ≈ 150 KB; 320x240 ≈ 38 KB.
- Optional double buffering at lower resolutions, depending on the microcontroller.
- Surfaces ("sub-framebuffers"): the main framebuffer is surface 0; others can be created for sprites, windows, etc. Each declares a transparent color (version 2).
- Mouse pointer: fixed image, part of the implementation. The framebuffer owns the image but does not draw it: the output module queries the framebuffer directly (not via bytecodes) and draws the pointer on top.
- Palette: fixed for now (set by the resistors on VGA; on DVI, the same palette via a software table). Future: configurable palettes, multiple palettes and color cycling.

Framebuffer design:

- Memory layout: same as FVB format 0 — two pixels per byte, first pixel in the upper 4 bits, row by row. Copying an uncompressed FVB image is close to a straight memory copy.
- Written in C: the framebuffer owns the raw pixel data as a `uint8_t` array. Two function pointers, one to draw a pixel and one to draw a horizontal line, are implemented and heavily optimized per pixel format (4 bpp now, 8 bpp later) and swapped when the mode changes.
- All primitives are built on these two functions; fills, filled shapes, clear and scroll go through the horizontal line, which works on whole bytes. A call through a function pointer cannot be inlined, so per-pixel calls cost one indirect call each; this mainly affects outlines and lines, not fills.
- Double buffering: the framebuffer holds two arrays and an index saying which one is being drawn and which one is on screen; swap buffers flips the index at the next VSync.
- Memory is allocated on demand when the mode is switched, sized for the chosen resolution and buffering; the previous buffers are freed first.
- A mode switch clears everything: uploaded images and fonts are removed from their slots (built-in fonts remain). This also keeps memory from fragmenting.
- Terminal mode also draws into the framebuffer, at the resolution chosen in the setup menu, using the same drawing functions as graphics mode. The output module works the same in every mode. (A classic text mode rendered by the output would save memory but force every output to understand fonts.)
- Scroll method: shifts the framebuffer contents horizontally and/or vertically (vertical = a single memory move), used by the terminal to scroll quickly. Also exposed as SPI command 0x2E.

### 2. Communication (SPI and UART)

- SPI for graphics mode (commands); UART for terminal mode.
- Includes the card's responses. Flow control via the busy pin.
- Pins (12, two rows of six): 2 power, 2 UART, 4 SPI, 1 busy (card signals its command queue is nearly full; the host pauses sending), 1 resync (a pulse makes the card discard any partial command and wait for a new opcode), 1 interrupt (card tells the host an event or response is ready), 1 VSync (host knows when the frame finished).
- No reset pin for now. Busy pin: high = busy, low = ready (the card holds it high while booting, so the host waits).
- SPI mode 0 (clock idles low, data sampled on the rising edge).
- UART default: 115200 baud, 8N1 (8 data bits, no parity, 1 stop bit); speed can be changed in the setup menu.
- Maximum SPI clock: reported by each card in the info query; 10 MHz on the Pico 2 (safe for the RP2350 as SPI peripheral).
- Two connectors: a dedicated serial header with the standard 6-pin FTDI cable layout, so the cable plugs straight in (for terminal-only use; only TX, RX and power are used, no flow control), and the 12-pin host connector (for SPI use).
- SPI receive queue: 8 KB by default, configurable at build time through a CMake parameter. The busy pin goes high when the queue reaches about 75%, leaving margin for bytes already in flight.
- Event queue: 64 events by default, configurable at build time through a CMake parameter. When full, the oldest events are dropped.

### 3. Images

- Separate module that uses the framebuffer.
- The card accepts only the FVB format (uncompressed or RLE, 4 bpp).
- Conversion from PNG, JPG or BMP and dithering to 16 colors are done on the PC by the image converter, not on the card.
- RLE images are decompressed on upload and stored uncompressed, so drawing is fast.
- Uploading to an occupied slot replaces the old image and frees its memory.
- Drawing from an empty slot does nothing (same for text with an empty font slot).

### 4. Fonts

- A font is a 1-bit-per-pixel image; colors are applied at draw time (foreground, background or transparent background).
- Fixed-width fonts only for now.
- About four fonts built into the firmware, selectable in terminal mode. Font slots 0–15 are reserved for built-in fonts (room to add more later); fonts uploaded by the host use slot 16 and up (FVF format).
- Initial built-in font sizes (may change later): 4x6 (compact, fits more text), 7x14 (a font drawn by Andre; the terminal default — at 640x480 it gives 91 columns by 34 rows), 8x16 (standard).
- Character coverage of the 7x14 font: ASCII, Latin characters (accents) and some graphic characters (e.g. box drawing), matching the terminal's UTF-8 subset. Other built-in fonts may cover fewer characters (e.g. the 4x6 font only ASCII); missing characters show the font's replacement character, defined in its FVF header.

### 5. Terminal

- VT220-compatible terminal mode using the full libvterm, including its screen layer (around 30 KB for a 91x34 screen, acceptable on the Pico 2).
- Can be wired to the RX/TX pins of a Raspberry Pi or to an FTDI cable on a PC.
- UTF-8 support with a subset of characters (Latin-1, box drawing, symbols); missing characters become a replacement character.
- Configurable keyboard layouts (e.g. US, US International, ABNT2, with dead keys). Layouts are not parsed on the card: a PC tool converts Linux XKB layouts into compact tables embedded in flash. Each table maps every USB HID key code to a character at four levels (normal, Shift, AltGr, Shift+AltGr), about 1 KB per layout, plus a small dead-key table.
- Setup menu, opened with Ctrl+F12: font, keyboard layout, UART speed, resolution and other options.
- No factory-reset key combination and no resolution-change confirmation. The setup menu only offers resolutions that the current output supports.
- No scrollback: lines that scroll off the top of the screen are discarded.
- Color support: the 16 ANSI colors, mapped directly onto the card's 16-color palette.
- Terminal type: xterm-16color (enables colors in programs like vim). On the connected computer, set TERM=xterm-16color for the serial console.
- UART speeds offered in the setup menu: 9600, 19200, 38400, 57600, 115200 (default), 230400, 460800 and 921600 baud. The higher speeds depend on the FTDI cable or host supporting them.
- Default layout on first boot: US. Built-in layouts in version 1: US, US International, Brazilian ABNT2, UK, German, French, Spanish, Italian and Portuguese (Portugal). All use the Latin alphabet, covered by the 7x14 font. Layouts needing other alphabets (e.g. Russian, Japanese) are left out until fonts support them.
- Rendering: libvterm reports which cells changed (damage callbacks); the terminal redraws only those cells in the framebuffer, never the whole screen. Scrolling uses the framebuffer scroll method.
- Cursor: green, solid block by default, blinking every half second; the remote program can switch it to underline or bar shapes, as xterm allows. The setup menu has options for the default cursor shape (block or not) and blinking (on or off).
- Text attributes:
  - Inverse: swaps foreground and background colors before drawing.
  - Underline: a row of pixels near the bottom of the cell, in the foreground color.
  - Blink: text alternates between visible and hidden every half second, together with the cursor.
  - Bold: setup-menu option between three styles: bright version of the color; character drawn twice, shifted 1 pixel right; or drawn twice, shifted 1 pixel right and down. Shifted pixels are clipped to the cell.
  - Italic: setup-menu option with three styles: off (drawn normally); halves (bottom half in place, top half shifted 1 pixel right); thirds (bottom third in place, middle third shifted 1 pixel right, top third shifted 2 pixels right). Shifted pixels are clipped to the cell.
  - Strikethrough: a row of pixels across the middle of the cell, in the foreground color (useful e.g. for Markdown).
  - Concealed (hidden) attribute: not supported; ignored.
- Special keys: the terminal maps each USB HID key code (plus modifiers) to a libvterm key and lets libvterm's keyboard input functions generate the xterm-style escape sequence, which is sent over the UART. libvterm also handles modes such as application cursor keys. Printable characters come from the configured keyboard layout.
- Bell: setup-menu option between a visual flash (screen inverted for a fraction of a second) and an audible bell, driven by a microcontroller pin connected to a buzzer. How the buzzer is driven (active buzzer or PWM tone) is an implementation detail, handled by the output module.
- Wide characters (emoji, CJK ideographs) occupy two cells, as libvterm reports; since the fonts are Latin-only, they are drawn as the font's replacement character, keeping both cells so the layout stays aligned.
- Mouse support: when a remote program (vim, htop, tmux) enables xterm mouse reporting, the terminal converts the USB mouse position from pixels to row and column and passes clicks, wheel and motion to libvterm's mouse functions, which generate the escape sequences sent over the UART. libvterm tracks when reporting is enabled or disabled. In terminal mode, the mouse pointer is visible when a mouse is connected and hidden when it is not.
- Resize: a serial line has no out-of-band channel like xterm's pseudo-terminal (where the kernel sends SIGWINCH). When the terminal size changes (font or resolution changed in the setup menu), the card resizes libvterm, clears the screen and sends an unsolicited size report over the UART in xterm's format: `ESC [ 8 ; rows ; cols t`. The same report answers a size query (`ESC [ 18 t`). Without the sharing tool, the user can run `resize` on the remote side.
- Terminal compatibility tests: the first version of the card had many problems with tmux and Neovim, so the automated tests always exercise both. The test harness starts tmux and Neovim in a pseudo-terminal on the PC, connects it to the test emulator's UART, sends scripted keystrokes (split panes, scroll, open files, colors, mouse), captures the framebuffer and compares it with reference images. First tests target the problems seen in version 1: resize, colors, spurious characters appearing on screen, and escape sequences leaking into the text. Tests should include escape sequences split across UART reads and unknown sequences, which must be buffered or ignored, never drawn.

### 6. Input

- USB keyboard and mouse on the card (TinyUSB in host mode on the native USB port, with a hub for keyboard and mouse).
- In the emulator, SDL3.
- Produces standardized events.
- Hot-plug: keyboard and mouse can be connected and disconnected while the card runs. The card immediately updates the keyboard/mouse connected bits (info query) and, in terminal mode, shows or hides the pointer.
- Key repeat: USB keyboards do not repeat keys themselves, so the card does it: repeat starts after 0.5 s and runs at about 30 per second. Fixed values, not configurable in the menu. Terminal mode only: in graphics mode the host receives just one pressed and one released event per key, and handles repeat itself if needed.
- Keyboard LEDs (Caps Lock, Num Lock, Scroll Lock): the card tracks lock state and updates the keyboard LEDs itself, in both modes.
- Pointer speed: one pixel per mouse unit, no acceleration, pointer always kept inside the screen. Starting point, to be tuned after observing how it behaves.

### 7. Output (video)

- Implementation chosen when building the firmware: VGA on Pico 2, DVI on Pico 2, SDL window on PC, or a custom output for another microcontroller, following a common interface.
- Reads from the framebuffer and draws.
- How the framebuffer is read is up to each output implementation: VGA reads it directly while drawing (via PIO), while DVI is better off building a whole line at a time, applying the palette.
- VGA on the Pico 2: reuse Andre's existing VGA implementation from version 1, which is already well optimized; it only needs to be adapted to the output module interface.
- Output module interface: report supported resolutions, start at a given resolution, notify the rest of the system at each VSync (used to swap buffers), and drive the bell.
- The host connector's VSync pin is wired directly to the VGA VSync line; the microcontroller does not drive it. (A DVI output would have no separate VSync line, so the firmware would have to generate it there.)
- Visual emulator window: opens at scale 2 (1280x960) by default; the scale is a command-line parameter of the emulator and accepts fractional values such as 1.5 (960x720). With fractional scales and nearest-neighbor filtering, pixels come out slightly uneven in width. The window can be resized, keeping the aspect ratio, using SDL3's built-in scaling (logical presentation).
- Visual emulator screenshot: Ctrl+Shift+F12 saves the current framebuffer as a PNG, at native resolution, for documentation and bug reports.

### 8. Configuration and storage

- Saves settings to flash (to a file in the emulator).
- Saved settings: terminal font, keyboard layout, UART speed, resolution, cursor shape and blinking, bold style, italic style, bell type (visual or audible), and default terminal colors (text and background; default light gray on black).
- Settings are written to flash only when the user leaves the setup menu, and only if something changed, to limit flash wear.
- Stored settings include a format version number and a checksum. The format is backward compatible: new fields are always appended at the end and existing fields never move. When newer firmware reads an older version, it keeps the existing values and fills the new fields with defaults. The card falls back to all defaults only if the checksum fails (e.g. a write interrupted by power loss).

### 9. System information

- Provides the platform-dependent data for the info query, such as total and available memory.

## Implementation

Written in C. "Virtual" modules are a set of function prototypes that each platform implements (chosen at build time); "final" modules are shared code that needs no per-platform implementation.

| Module | Required | Type |
| --- | --- | --- |
| Framebuffer | Yes | Final |
| Communication | No | Virtual |
| Images | No | Final |
| Fonts | Yes | Final |
| Terminal | No | Final |
| Input | Yes | Virtual |
| Output | Yes | Virtual |
| Configuration and storage | Yes | Virtual |
| System information | Yes | Virtual |

Development order:

1. Walking skeleton: a minimal framebuffer that only draws a few pixels on screen, with no real terminal or commands yet. From this same skeleton, build all four targets: visual emulator (SDL3), test emulator, Pico 2 with VGA, and WebAssembly. This validates the build setup, the module split and every platform early.
2. Then module by module, starting with the framebuffer. Order of the remaining modules (communication, images, fonts, terminal, input, output, configuration and storage, system information) still to be decided.

Core split on the Pico 2:

- **Core 1**: generates video from the framebuffer and handles input. Each input becomes an event consumed by Core 0.
- **Core 0**: runs communication, receives commands and draws into the framebuffer through the framebuffer API.

USB on the Pico 2: TinyUSB in host mode on the native USB port, connected to a USB hub with at least two ports (keyboard and mouse). Firmware flashing and debugging via SWD.

### Emulators

Two emulators, compiling the same final-module code and swapping only the virtual modules:

- **Visual emulator** (for Andre): video output and input via SDL3; lets you see results and interact. Runs on two threads mirroring the two cores: the main thread plays Core 1 (video and input, since SDL3 requires the window and events on the main thread); the second thread plays Core 0 (communication and drawing). Talks to the host over a TCP socket, both directions (works on Linux, Mac and Windows, and the host can be on another machine). With no pins, interrupt and VSync become special messages on the return path. To feel closer to the real Pico 2, the visual emulator limits communication throughput to the real SPI rate (on by default, can be turned off), and runs its frame rate and VSync at about 60 Hz like the real VGA output, using its own timer rather than the PC monitor's refresh rate (which may be 75, 120 or 144 Hz) (exact performance matching is not possible, since the code runs natively). The test emulator has no such limit and runs at full speed.
- **Test emulator** (mainly for Claude, developing via Claude Code): headless; output saves the framebuffer as PNG (and as text, one hex character per pixel) and input is emulated. Runs on a single thread to be fully deterministic. Instantiated by the test itself: its communication module uses internal calls, no socket. Used for unit tests: the test sends commands through the client library, captures the framebuffer and compares against a reference image or checks specific pixels. On failure it writes a PNG report with three images side by side: expected, differing pixels highlighted in red, and actual.

WebAssembly build of the visual emulator: for the project web page, where users can watch the demo and try commands. Notes: no TCP sockets in the browser (communication would come from the page's JavaScript, or WebSocket), and threads require special server headers. Page UI: a text field for the UART (terminal mode) and a dropdown of SPI commands; choosing a command shows fields for its parameters (e.g. X, Y and color of a line), and the page displays the assembled command bytes as text, doubling as documentation.

### Host client library

C code that builds the SPI commands so the host never handles raw bytes (e.g. a draw-line function instead of sending the bytes by hand). The library only generates bytes and knows nothing about transport: for each command, the user passes a byte array and its maximum size; the library fills the array and returns the number of bytes written, or -1 if the array is too small. Sending over SPI is up to the user. The library also parses bytes received from the card (info query responses and events).

## Ways to draw on screen

1. **Application on the microcontroller itself**, running on the other core. Does not use the communication module and can read and modify the framebuffer directly.
2. **UART**: the card behaves as a VT220 terminal, no graphics.
3. **SPI**: works like an X11 terminal. Since the full framebuffer cannot be updated at 60 fps over SPI, the host sends commands and the card draws.

## Operating flow

- On power-up the card enters terminal mode (UART) but also listens on SPI. If the firmware is built without the terminal module, the card boots with no active mode and it is the user's responsibility to set one (e.g. the host sends the mode-switch command).
- An SPI command switches to graphics mode; from then on the card accepts the other SPI commands.
- A command switches back to terminal mode.
- No keyboard shortcut to leave graphics mode.
- In graphics mode the UART is disabled (initially).

## SPI protocol

- Bytecode based: one byte identifies the command, and each command has its own parameter format.
- No generic length field: variable-length commands already state their own size (text length, number of points or pixels, file size, width and height). Version compatibility is checked via the protocol version in the info query.
- Most commands have no response. The card only sends data to the host for info responses and events.
- Every ready response asserts the interrupt pin.
- Multi-byte values are little endian.

## Command groups

### Opcode ranges

| Range | Group |
| --- | --- |
| 0x00–0x0F | Info and initialization |
| 0x10–0x1F | Upload |
| 0x20–0x5F | Framebuffer drawing (0x40 opcodes) |
| 0x60–0x7F | 3D graphics (0x20 opcodes, version 2) |
| 0x80–0x8F | Surfaces (version 2) |
| 0x90–0xEF | Reserved |
| 0xF0–0xFF | Special commands |

### Info (0x00)

Query command. The response is not sent directly: it goes into the event queue as an info event (type 3), followed by these 18 bytes, and reaches the host through the event stream like any other event:

| Field | Size | Description |
| --- | --- | --- |
| Protocol version | 1 byte | Command language version |
| Current mode and resolution | 1 byte | Same format as the mode-switch byte |
| Total memory | 32 bits | In bytes |
| Available memory | 32 bits | Total free memory, in bytes |
| Largest free block | 32 bits | Largest contiguous free block, in bytes; the biggest upload that fits |
| Resolution capabilities | 16 bits | Low byte = resolutions supported with single buffer; high byte = resolutions supported with double buffer. Same bit order in both (bit 0 = 640x480, bit 1 = 640x240, bit 2 = 320x240; other bits reserved, up to 8 resolutions) |
| Device capabilities | 1 byte | Bit 0 = keyboard connected, bit 1 = mouse connected, bits 2–4 = output type (0 = VGA, 1 = DVI, 2 = emulator, others reserved), bits 5–7 reserved |
| Maximum SPI clock | 1 byte | In MHz (10 on the Pico 2; slower chips report less) |

### Initialization (0x01 — mode switch)

One parameter byte:

- Upper 4 bits (mode): 0 = terminal, 1 = graphics with single buffer, 2 = graphics with double buffer, others reserved. Double buffering doubles framebuffer memory (e.g. about 76 KB at 320x240); the card rejects it if memory is insufficient.
- Lower 4 bits (resolution): 0 = 640x480, 1 = 640x240, 2 = 320x240, others reserved. When the host switches to terminal mode, the resolution bits are ignored: the terminal always uses the resolution saved in the setup menu.

### Upload

- 0x10 image (FVB), 0x11 font (FVF).
- Parameters: slot (16 bits, chosen by the host), file size (32 bits), then the whole file.
- No response.
- 0x12 delete image slot, 0x13 delete font slot: parameter is the slot (16 bits); frees its memory. Built-in font slots 0–15 cannot be deleted.
- Slot numbers are 16 bits in every command that uses them (upload, delete, text, image, advanced image).
- The host is responsible for checking available memory (info query) before uploading. If an upload does not fit, the card silently discards it; no error event is sent.

### Events

- Asynchronous event stream (no fetch command): SPI is full duplex, so for every byte the host sends, it receives one from the card. The card sends queued events back-to-back in this return stream, or 0xFF when it has nothing to send. When the host has no command to send but wants to read, it sends 0xFF no-ops. The host recognizes an event by its first byte (never 0xFF) and knows the rest of its length from the type, so 0xFF bytes inside an event are not confused with idle. The interrupt stays asserted while the queue is not empty.
- Mouse-motion events are disabled by default; they are turned on or off with special command 0xF1.

Event format:

- First byte: 3 bits type (0 = keyboard, 1 = mouse button, 2 = mouse motion, 3 = info response, 4 = echo response, 5–6 reserved, 7 never used), 1 bit pressed/released, 4 bits modifiers (Shift, Ctrl, Alt, Super). Because type 7 is never used, an event's first byte can never be 0xFF. Modifiers apply to all event types.
- Echo response: 1 byte, the same byte the host sent with 0xF3.
- Keyboard: physical key code in USB HID (1 byte), followed by the character translated by the card's configured layout, in UTF-8 (1 to 4 bytes; the first UTF-8 byte gives the length). Keys with no character (arrows, F1, etc.) send a single zero byte.
- Mouse button: button number (1 byte: 0 = left, 1 = right, 2 = middle, 3 = wheel up, 4 = wheel down), then X and Y of the click (16 bits each).
- Mouse motion: absolute X and Y (16 bits each), relative X and Y (signed 16 bits each) and 1 byte of pressed buttons.

### Framebuffer drawing

General rules:

- Coordinates are signed 16-bit (drawing partly off-screen is allowed; the card clips).
- Colors are 1 byte (only the low 4 bits used today; ready for 8 bpp).
- Color is passed with each command.
- In version 1, all commands draw to the main framebuffer.

| Opcode | Command | Parameters |
| --- | --- | --- |
| 0x20 | Clear | color |
| 0x21 | Pixel | X, Y, color |
| 0x22 | Pixels, same color | count (16 bits), color, then X and Y of each pixel |
| 0x23 | Pixels, different colors | count (16 bits), then X, Y and color of each pixel |
| 0x24 | Line | start X, Y, end X, Y, color |
| 0x25 | Polyline / polygon | point count (16 bits), color, filled (1 byte), then X and Y of each point; if filled, the last point joins the first when not already joined |
| 0x26 | Circle | center X, Y, radius (16 bits), color, filled (1 byte) |
| 0x27 | Rectangle | corner X, Y, width, height (16 bits each), color, filled (1 byte) |
| 0x28 | Text | X, Y, font slot, foreground color, background color (255 = transparent), text length (16 bits), UTF-8 text |
| 0x29 | Image | X, Y, image slot; draws the whole image |
| 0x2A | Advanced image | X, Y, image slot, options byte, optional sub-region (X, Y, width, height, 16 bits each) |
| 0x2B | Raw pixels | X, Y, width, height (16 bits each), then data at two pixels per byte, same as FVB format 0 |
| 0x2C | Swap buffers | none; swap happens at the next VSync |
| 0x2D | Show FPS | 1 byte (0 = off, 1 = on) |

0x2E — Scroll: X offset and Y offset (signed 16 bits each; positive Y = up, negative Y = down; positive X = left, negative X = right), then background color for the exposed area. Performance: vertical scrolling is a single memory move and is the fastest; horizontal scrolling is slower because each row is moved separately; an odd X offset is slower still, because at 4 bpp every byte must be shifted by half a byte.

Advanced image options byte: 1 bit horizontal flip, 1 bit vertical flip, 2 bits rotation (0, 90, 180 or 270 degrees), 1 bit use sub-region (off = whole image).

Raw pixels draw straight into the framebuffer without using a slot, for content shown once; upload is better for images drawn repeatedly.

The text command always draws a single line: line breaks are not interpreted and there is no automatic wrapping. In graphics mode the font always comes from the slot given in the text command; the font chosen in the setup menu applies only to the terminal.

### Mouse pointer

- Special command 0xF2: show or hide the pointer (1 byte: 0 = hide, 1 = show). Position is updated automatically by the card, which reads the mouse directly; the image is fixed.

### Special commands

- **Demo (0xF0)**: runs an on-screen demo that showcases the card and also serves as API documentation. Runs on the card itself; multiple pages navigated with Page Up and Page Down on the card's keyboard. First pages: a visual showcase. Following pages: a few commands per page, each with its format and a drawing made with it below.
- **No-op (0xFF)**: does nothing. Used on SPI when the host needs to read a response and has no command to send: it sends 0xFF repeatedly while reading the card's bytes.
- **Mouse-motion events (0xF1)**: enable or disable mouse-motion events (1 byte: 0 = off, 1 = on). Off by default.
- **Mouse pointer (0xF2)**: show or hide the pointer (1 byte: 0 = hide, 1 = show).
- **Ack / echo (0xF3)**: 1 byte chosen by the host; the card answers with the same byte through the event stream. Lets the host check whether the command stream is in sync; if the answer is missing or wrong, the host pulses the resync pin.
- **Defragment (0xF4)**: compacts uploaded images and fonts to merge free memory into one block. Possible because the host only refers to slots by number: the card moves the data and updates its slot table. The framebuffer is never moved (the video output reads it continuously). The busy pin stays high until it finishes. The host can compare available memory and largest free block in the info query to decide when to call it.

### Version 2

- **Surfaces** (0x80–0x8F): select surface, create surfaces, copy rectangles between surfaces honoring the transparent color, and surface composition.
- **3D wireframe** (0x60–0x7F): the host uploads a model (vertices and edges) to a slot, then sends only rotation, position and camera; the card computes and draws, using fixed point on microcontrollers without an FPU.

## Support tools (PC)

- **Image converter**: converts PNG or JPG to FVB, applying dithering.
- **Font converter**: converts a font drawn in PNG to FVF.
- **Test host**: simple application that simulates the host and connects to the emulator; uses the client library, testing both at once.
- **Keyboard layout converter**: reads Linux XKB layouts (xkeyboard-config) through libxkbcommon and generates the compact layout tables built into the firmware.
- **Terminal sharing tool**: connects a pseudo-terminal on the PC to the serial port. It reads everything coming from the card, strips size reports (`ESC [ 8 ; rows ; cols t`) from the stream and applies them to the pseudo-terminal, so the kernel sends SIGWINCH to the running program, as in xterm. It also queries the size on startup.

## File formats

### Image format — FVB (Fortuna VGA Bitmap)

Header (9 bytes, little endian):

| Field | Size | Description |
| --- | --- | --- |
| Magic | 2 bytes | Letters "FB" |
| Version | 1 byte | Format version |
| Width | 16 bits | In pixels |
| Height | 16 bits | In pixels |
| Transparent color | 1 byte | 0–15 = color index; 255 = no transparency |
| Format | 1 byte | 0 = uncompressed, 1 = RLE, others reserved |

Data:

- **Format 0 (uncompressed)**: two pixels per byte, first pixel in the upper 4 bits. With odd width, each row ends with a zero-padded half byte.
- **Format 1 (RLE)**: each byte has 4 bits of count (1 to 16 pixels) and 4 bits of color. Each row starts a new run; no run crosses into the next row.

### Font format — FVF

- Separate format from FVB but in the same family: own 2-byte magic, 1-byte version, little-endian values.
- 1 bit per pixel (8 pixels per byte); fixed width, same for all characters.
- The file stores the font as a character sheet (an image), side by side over several rows, which makes conversion from PNG easy. On load, the card or emulator slices and stores characters individually (each character starting on a new byte, with padding at the end of each row, for performance).
- The default font lives in flash, already sliced.
- No compression: an 8x16 font with 512 characters takes about 8 KB.

Header:

| Field | Size | Description |
| --- | --- | --- |
| Magic | 2 bytes | Letters "FF" |
| Version | 1 byte | Format version |
| Format | 1 byte | 0 = uncompressed, others reserved for future compression |
| Character width | 1 byte | In pixels |
| Character height | 1 byte | In pixels |
| Characters per sheet row | 16 bits | Number of columns in the sheet |
| Range count | 1 byte | Number of Unicode ranges |
| Replacement character | 32 bits | Unicode code point drawn when a character is not in the font |

Range table (one entry per range, e.g. A–Z, a–z, 0–9, a Unicode block):

| Field | Size |
| --- | --- |
| First Unicode code point | 32 bits |
| Character count | 16 bits |

Characters appear in the sheet in order, range by range.

### Font converter input (PC)

- A PNG with the character sheet, plus a UTF-8 JSON file describing the font.
- The JSON gives the character size (width and height) and the list of ranges, each with a first and last character.
- Characters can be written directly (e.g. "A" to "Z") or as Unicode code points (e.g. "U+0020") for ones that can't be typed or seen.
- Characters per sheet row are computed from the image width.
- The JSON also names the replacement character, written directly or as a U+ code point, like the ranges.

## Open points

- Version 2: surface composition — compose every frame or keep a scene drawn in the framebuffer; possibly using X11's damage concept.
- Version 2: 3D wireframe graphics (see Version 2 commands).
- Version 3: audio support. Initial idea: three tone (music) channels, one noise channel, and possibly one wave/sample channel.
- Future: 8 bits per pixel, configurable palettes with color cycling, proportional fonts.
