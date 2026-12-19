# Fortuna Graphics Card

A 16-color graphics card built on a microcontroller (Pico 2 first), written in C. One platform-independent core runs on the card and on the PC as emulators (SDL3 visual emulator, headless test emulator, WebAssembly). Hosts drive it over SPI (graphics commands) or UART (VT220 terminal via libvterm).

@doc/WORKING_AGREEMENT.md

## Project-specific rules

- Project docs live in `doc/` (not `docs/`): the agreement's `docs/STATUS.md`, `docs/DECISIONS.md` and `docs/OPEN_QUESTIONS.md` are `doc/STATUS.md`, `doc/DECISIONS.md` and `doc/OPEN_QUESTIONS.md` here.
- Session handoff: when updating `doc/STATUS.md` at the end of a session, also move Done entries older than the last day or two to `doc/status-history.md` (verbatim, oldest first) and refresh the "Where things stand" summary, so `STATUS.md` stays small.
- `doc/CORNER_CASES.md`: situations for about 1% of uses or fewer, with the accepted behavior and the fix if one ever matters. When a provisional behavior is that rare, propose it for this file instead of `OPEN_QUESTIONS.md`.
- Tasks are referred to by number (e.g. "task 6.4"), see `doc/tasks.md` (pending sections) and `doc/tasks-done.md` (sections all done). Numbers are stable: append new tasks, never renumber. Tick the box when a task is done; when a whole section is done, move it to `doc/tasks-done.md` with its number.
- Git: commit straight to `master` for now (may move to branch-per-task later).
- Andre decides the development order: work on the task he names; don't pick the next task yourself.
- MCP servers: this is a coding project. Use only GitHub (repo, PRs, issues) and Playwright (testing the WebAssembly page). Do not call any other MCP server or connector (Gmail, Google Drive/Docs/Sheets/Slides/Calendar, Notion, Dropbox, Canva, Claude Docs, tldraw, Tripadvisor, Zillow, etc.), and don't search for their tools. Treat them as disabled.
- The skeleton is the host program `tools/fortuna-host` (sequence in `skeleton.c`): every task that adds a command extends it, so Andre can check the latest round by running it against the emulator (`make run`, then `make skeleton` in another terminal) or the Pico (`fortuna-host --spi` on the bench Pi). The card starts in terminal mode on every platform (UART: TCP port 5551 on the SDL emulator, `make shell` puts a shell on it; the skeleton switches to graphics and back) and prints each command it runs (SDL emulator). The skeleton's test picture is built from drawing commands in `tools/fortuna-host/picture.c`; `tests/test_skeleton` sends the same bytes through the test emulator and compares with `tests/reference/skeleton.png`, so visible features extend the picture there.
- The WebAssembly page grows the same way: a task that adds a command also adds its entry to `COMMANDS` in `platforms/wasm/shell.html` and its `fc_*` builder to `EXPORTED_FUNCTIONS` in `platforms/wasm/CMakeLists.txt`.
- `doc/protocol.md` (SPI commands, events, info query) and the virtual-module function prototypes are module interfaces: any change needs Andre's approval.

## Where to read (load only what the task needs)

| Working on | Read |
| --- | --- |
| Anything (start of session) | `doc/STATUS.md` (older Done entries: `doc/status-history.md`, only when needed) |
| Architecture, platforms, emulators, client library, tools, dev order | `doc/overview.md` |
| SPI opcodes, events, info query, upload | `doc/protocol.md` |
| Framebuffer (task 6) | `doc/modules/framebuffer.md` |
| Communication (task 1) | `doc/modules/communication.md` + `doc/protocol.md` |
| Images, FVB format (task 8) | `doc/modules/images.md` |
| Fonts, FVF format (task 7) | `doc/modules/fonts.md` |
| Terminal, setup menu (task 9) | `doc/modules/terminal.md` |
| Input, keyboard/mouse, keyboard layouts (task 2) | `doc/modules/input.md` |
| Output, video, emulator window (task 3) | `doc/modules/output.md` |
| Configuration and storage (task 4) | `doc/modules/config-storage.md` |
| System information (task 5) | `doc/modules/system-info.md` |
| GUI mode, windows (task 17) | `doc/modules/gui.md` + `doc/protocol.md` |
| Frame budget, drawing times on the Pico (bench) | `doc/performance.md` |

Before revisiting a topic, check `doc/DECISIONS.md`.

## Architecture in brief

- **Final modules** (shared C code): framebuffer, images, fonts, terminal, gui (GUI mode's window table).
- **Virtual modules** (prototypes implemented per platform, chosen at build time): communication, input, output, configuration and storage, system information.
- Platforms: Pico 2 + VGA (later DVI), visual emulator (SDL3, two threads mirroring the two cores, TCP to host), test emulator (headless, single-threaded, deterministic, PNG + hex-text framebuffer capture), WebAssembly.
- Pico 2 cores: Core 1 = video output + input; Core 0 = communication + drawing.
- Framebuffer: 4 bpp, two pixels per byte, high nibble first (same as FVB format 0). Pixel format fixed per binary (`FORTUNA_BPP` in CMake), so `fb_set_pixel`/`fb_get_pixel` are inline; all primitives build on them and `fb_hline`, clipped to the framebuffer bounds.

## Source layout

```
src/<module>/            one folder per module; shared modules hold their code directly
src/<virtual>/<name>.h   interface of a virtual module (comm, input, output, config, sysinfo)
src/<virtual>/<platform>/  per-platform implementation (pico2 or pico_vga, sdl, test, wasm; comm/direct = base shared by test and wasm)
platforms/<target>/      main + CMake for each target (pico2, sdl, test, wasm)
client/                  host client library
tools/                   PC tools
tests/                   tests (test emulator)
site/                    web site pages (GitHub Pages, `make site`; API page generated by tools/site-api)
```

## Language and dependencies

- C23 for everything (firmware, emulators, client library, PC tools).
- Approved dependencies: libvterm, TinyUSB, SDL3, libxkbcommon (layout converter only), stb_image / stb_image_write (vendored), Pico SDK, Emscripten, Python + Pillow (development only: `tools/demo-art/paintings.py`; no build needs it). Ask before adding anything else.
- Tests: no framework — test executables with an in-house check macro, run by CTest.

## Build and test

PC side (`Makefile` in the root, a thin wrapper over CMake/Ninja):

```
make help     # list all targets (PC, wasm, bench Pi, Pico)
make          # build SDL + test emulators and tests (build/pc)
make test     # build, then run CTest
make run      # start the SDL visual emulator (SDL_ARGS="--scale 1.5 ..."; Ctrl+Shift+F11 = screenshot)
make wasm     # build WebAssembly with emcmake (build/wasm)
make serve    # serve the wasm build on http://localhost:8000/fortuna.html
make skeleton # run the skeleton host program against the running emulator (TCP)
make site     # web site in build/site (make wasm first for the emulator); make site-serve
make shell    # fortuna-term: a shell on the running emulator's terminal (UART on TCP 5551)
make layouts  # regenerate the keyboard layouts (src/input/layouts/) with xkb-convert (needs libxkbcommon)
make host     # client library + host tools only (build/host), e.g. on the bench Pi
```

A native toolchain builds sdl + test; the Emscripten toolchain builds wasm (`if (EMSCRIPTEN)` in `CMakeLists.txt`). Shared settings (C23, `fortuna_warnings()` = `-Wall -Wextra -Wpedantic -Werror`) are in `cmake/fortuna.cmake`. Vendored code lives in `third_party/`. Test outputs (PNG, hex text, `<name>.fail.png` reports) land in `build/pc/tests/`. Reference images are PNGs in `tests/reference/`; `make update-refs` rewrites them (look at them before committing).

Pico 2 (on the bench Pi; Pico SDK in `~/pico/pico-sdk`, with its `lib/tinyusb` checked out at master commit befe85e0e): a separate Pico SDK project with its own Makefile (adapted from `~/digital-bench/sample/pico/`), run from `platforms/pico2/`:

```
make          # build build/pico2/fortuna.elf (.uf2, .bin)
make check    # check the SWD connection (writes nothing)
make flash    # build, program over SWD, run
make log      # printf output, RTT over SWD (not while flashing); make uart = Pi UART pins
```

The SDK's interface libraries compile inside our target, so the Pico project puts `FORTUNA_WARNINGS` on our source files only, and turns on GNU C (the SDK uses `asm`). VGA pins: HSYNC GP16, VSYNC GP17, blue GP18, green-lo GP19, green-hi GP20, red GP21 (fortuna-vga circuit). UART (terminal): UART0, GP0 TX, GP1 RX, 115200 8N1. Bell: GP11, high = sounding, driven low when quiet. Host pins: busy GP13 (high = busy), interrupt GP6 (low = events pending), resync GP12 (falling edge, pulled up); VSync is the VGA VSYNC pin GP17. Demo: GP10 low at power-on starts the demo (0xF0) without a host.
