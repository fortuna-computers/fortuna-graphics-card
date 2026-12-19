# Fortuna Graphics Card

## Overview

Fortuna is a generic graphics card built on a microcontroller. The code is modular: the same core runs, with small changes, on several microcontrollers (e.g. Pico 2) and on the PC as an emulator of the card (using SDL3).

Architecture principle: keep the platform-independent core separate from the hardware-specific parts (video output, input, communication, storage, system info).

Detailed requirements are split per module (see [CLAUDE.md](../CLAUDE.md) for the index):

- [Framebuffer](modules/framebuffer.md)
- [Communication](modules/communication.md)
- [Images](modules/images.md)
- [Fonts](modules/fonts.md)
- [Terminal](modules/terminal.md)
- [Input](modules/input.md)
- [Output](modules/output.md)
- [Configuration and storage](modules/config-storage.md)
- [System information](modules/system-info.md)
- [SPI protocol and command reference](protocol.md)

## Implementation

Written in C. "Virtual" modules are a set of function prototypes that each platform implements (chosen at build time); "final" modules are shared code that needs no per-platform implementation.

| Module | Required | Type |
| --- | --- | --- |
| Framebuffer | Yes | Final |
| Communication | No | Virtual |
| Images | No | Final |
| Fonts | Yes | Final |
| Terminal | No | Final |
| GUI (window table, `src/gui/`) | No | Final |
| Input | Yes | Virtual |
| Output | Yes | Virtual |
| Configuration and storage | Yes | Virtual |
| System information | Yes | Virtual |

Development order:

1. Walking skeleton: a minimal framebuffer that only draws a few pixels on screen, with no real terminal or commands yet. From this same skeleton, build all four targets: visual emulator (SDL3), test emulator, Pico 2 with VGA, and WebAssembly. This validates the build setup, the module split and every platform early.
2. Then module by module, starting with the framebuffer; Andre picks each next task ([tasks.md](tasks.md)).

Core split on the Pico 2:

- **Core 1**: generates video from the framebuffer and handles input. Each input becomes an event consumed by Core 0.
- **Core 0**: runs communication, receives commands and draws into the framebuffer through the framebuffer API.

USB on the Pico 2: TinyUSB in host mode on the native USB port, connected to a USB hub with at least two ports (keyboard and mouse). Firmware flashing and debugging via SWD.

### Emulators

Two emulators, compiling the same final-module code and swapping only the virtual modules:

- **Visual emulator** (for Andre): video output and input via SDL3; lets you see results and interact. Runs on two threads mirroring the two cores: the main thread plays Core 1 (video and input, since SDL3 requires the window and events on the main thread); the second thread plays Core 0 (communication and drawing). Talks to the host over a TCP socket, both directions (works on Linux, Mac and Windows, and the host can be on another machine). With no pins, interrupt and VSync become special messages on the return path. To feel closer to the real Pico 2, the visual emulator runs at about the card's speed (on by default, `--no-spi-limit` turns it off): SPI at the bench clock (`--spi-hz`, default 1.2 MHz, the advertised maximum) and drawing at a cost per pixel measured on the Pico (see `DECISIONS.md`), and runs its frame rate and VSync at about 60 Hz like the real VGA output, using its own timer rather than the PC monitor's refresh rate (which may be 75, 120 or 144 Hz); it always presents with vsync so the window doesn't tear, and on a ~60 Hz monitor the monitor alone sets the pace (a timer on top would beat against it) (exact performance matching is not possible, since the code runs natively). The test emulator has no such limit and runs at full speed.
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

## Support tools (PC)

- **Image converter** (`fvb-convert`, `build/pc/tools/`): converts PNG, JPG or BMP to FVB. Without options every pixel must be a card color (draw with `tools/fvb-convert/fortuna.pal`, a JASC-PAL palette for GrafX2); `--dither=fs` or `--dither=ordered` map other colors. Transparency from alpha (`--transparent N` or the PNG color key); raw or RLE, whichever is smaller. `fvb-convert --to-png FILE.fvb FILE.png` goes the other way (a screenshot read back with 0x03/0x04, any FVB), in the card's palette, the transparent color as alpha 0.
- **Font converter** (`fvf-convert`): converts a font drawn in PNG, plus a text description of its Unicode ranges, to FVF; `--c NAME` writes a built-in font's C source (`make fonts`).
- **Test host** (`tools/fortuna-host`, the skeleton): simple application that simulates the host and connects to the card (SPI on the bench Pi by default, `--tcp` for the emulator); uses the client library, testing both at once.
- **Keyboard layout converter** (`xkb-convert`, `make layouts`): reads Linux XKB layouts (xkeyboard-config) and the Compose file through libxkbcommon and generates the layout and dead-key tables built into the firmware (`src/input/layouts/`, checked in). Built only where libxkbcommon is installed.
- **Web site API page** (`site-api`, `make site`): writes the site's `api.html` and its pictures from the demo's API tables, on the test emulator.
- **Terminal sharing tool** (`fortuna-term`, `make shell`, `make pico-shell`): connects a pseudo-terminal on the PC to the serial port (`/dev/serial0` by default, `--tcp` for the emulator). It reads everything coming from the card, strips size reports (`ESC [ 8 ; rows ; cols t`) from the stream and applies them to the pseudo-terminal, so the kernel sends SIGWINCH to the running program, as in xterm. It also queries the size on startup.

## Open points

- Version 2: 3D wireframe graphics (see Version 2 commands).
- GUI support: GUI mode and the window manager's side on the card, see [gui.md](modules/gui.md) (task 17).
- Version 3: audio support. Initial idea: three tone (music) channels, one noise channel, and possibly one wave/sample channel.
- Future: 8 bits per pixel, configurable palettes with color cycling, proportional fonts.

## Future board (ideas, 2026-12-19)

Exploration only; nothing decided. Full evaluation: https://claude.ai/artifact/VMWdU3kGQshu7T359LV2Fi

- **256 colors (8 bpp).** Goal: low resolutions double buffered for games, high resolutions single buffered for the GUI; the terminal stays at 16 colors. RAM (520 KB): 320x240 double 150 KB, 424x240 double 203 KB, 640x480 single 300 KB, 848x480 single 397 KB (tight); 640x480 and 848x480 double don't fit, and a 640x480 8 bpp terminal (+ libvterm 236 KB) wouldn't either. So both formats live in one binary, reversing "pixel format fixed per binary" (2026-11-27); per-format inner loops chosen once per call keep drawing fast. Open: format fixed by the mode, or chosen by the host in the mode switch (protocol change). Hardware: VGA needs 8 color pins (fixed 3-3-2 palette, pins re-assigned to be consecutive); DVI (HSTX) gives a software palette, configurable palettes and color cycling. Cost: drawing commands send the same bytes (colors are already 1 byte); raw pixels and uploads double over SPI, and less room is left for slots; an 8 bpp RLE FVB format would help.
- **Bluetooth keyboard and mouse (Pico 2 W).** Feasible on paper: BTstack (Pico SDK) has Classic and BLE HID host examples; the radio uses GP23-25 and 29 (no conflicts), one PIO state machine and one DMA channel, ~80 KB flash and ~20 KB RAM. A Bluetooth backend of the input module produces the same `InputEvent`s as USB. Risks: BTstack host maturity (freezes reported with Classic + BLE together), video timing on Core 1 (radio interrupts next to the VGA line interrupt), the radio bus speed at our 201.6 MHz clock (`CYW43_PIO_CLOCK_DIV`), flash writes for pairing keys (a monitor blink), a pairing page in the setup menu. Next step if pursued: a bench test, Pico 2 W with today's firmware and VGA plus BTstack's `hog_host_demo` feeding the terminal, watching for missed video lines. Fix the current board's VGA dropout first.
