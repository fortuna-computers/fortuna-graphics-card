# Status

## Done

- Requirements split per module (`overview.md`, `protocol.md`, `modules/*.md`); task list numbered (`tasks.md`).
- `CLAUDE.md` created; layout, dependencies, branching and image-spec gaps decided (see `DECISIONS.md`).
- Task 10.1 done: the walking skeleton builds and runs on all four targets: SDL visual emulator, test emulator (`tests/test_skeleton`, PNG + hex capture), WebAssembly (checked in headless Chromium) and Pico 2 with VGA (flashed over SWD on the bench Pi, test picture checked on the monitor). Commands in `CLAUDE.md` § Build and test. Framebuffer/output interfaces are provisional (`OPEN_QUESTIONS.md`).
- Pico VGA output (`src/output/pico_vga/`): 640x480-only port of fortuna-vga's driver. Pointer, FPS overlay and 320/640x240 modes are not ported yet (tasks 3.2, 3.3).
- Palette switched to the fortuna-vga DAC (bit 3 red, bits 2..1 green, bit 0 blue).
- Tasks 6.1, 6.2 done: pixel format fixed per binary (`FORTUNA_BPP`), inline `fb_set_pixel`/`fb_get_pixel`, `fb_hline` on whole bytes, clipping to the framebuffer bounds with signed 16-bit coordinates (`tests/test_framebuffer.c`).
- Task 6.3 done: primitives in `src/framebuffer/primitives.c` (clear, line, rect, circle, polyline, filled polygon), tests and reference images in `tests/test_primitives.c`. The skeleton test picture now draws with them and shows a showcase in the bottom half (`tests/reference/skeleton.png`); from now on each visible feature extends it (rule in `CLAUDE.md`).
- Task 10.2 done: reference-image helper `tests/reference.h` (`CHECK(reference_match(&fb, "name"))`), PNG references in `tests/reference/`, failure report PNGs, `make update-refs`.

- Communication, first round (info query only, no framebuffer commands): shared core in `src/comm/` (receive queue with busy at 75%, dispatcher with info and no-op, event queue dropping the oldest, event stream), transports for test (`comm_test_transfer`), SDL (framed TCP on port 5550, SPI rate limit, `--no-spi-limit`), wasm (`Module.fortunaTransfer` in the page) and Pico 2 (SPI0 peripheral, mode 3, GP2–5); sysinfo for emulators and Pico 2 (tasks 5.1, 5.2); client library `client/` with `fc_info` and the event parser (11.1, partial); `tools/fortuna-host`, the new skeleton: runs every implemented command over `--tcp` (emulator) or `--spi` (Pi) (1.13). Cards start black; the SDL emulator prints each command. Tests in `tests/test_comm.c`; TCP and wasm checked by hand (Python client, headless Chromium).
- Code review (2026-11-27): SPI queue size must be a power of two (static_assert); SDL emulator drops a host that stalls mid-message (2 s timeout); Pico overrun counters atomic; unknown bytes logged once per run; logging rule and shared emulator pieces in `DECISIONS.md`.
- Task 11.3, first round: the wasm page has the SPI command dropdown (Info only so far), live byte view with the matching `fc_*` call, Send, and an event log decoded by the client library; UART field shown disabled (task 9). Checked in headless Chromium. Parameter fields are generic but untested until a command with parameters arrives.
- Drawing commands 0x20-0x27 over SPI (clear, pixel, both pixel lists, line, polyline/polygon, circle, rectangle): command table `src/comm/commands.c`, handlers `src/comm/draw_commands.c`, streaming lists in `dispatch.c`; `comm_init(fb)`; client builders `fc_clear`..`fc_rect` (11.1 grows); tests `tests/test_draw_commands.c` (each command vs its primitive, wire layout, a 12 KB list through the 8 KB queue, split commands, the 256-point limit). The test picture moved into the host skeleton as commands (`tools/fortuna-host/picture.c`, plus pixel lists and a zigzag); `src/skeleton/` removed. The wasm page offers all of them (point-list fields). Checked: SDL emulator over TCP with `fortuna-host`, wasm page in headless Chromium. Not yet 0x28 text, 0x29/0x2A images, 0x2B raw pixels, 0x2C-0x2E.

## Next

- Andre picks the next task.
- SPI checked on the bench (2026-11-27): `make spi` runs the skeleton on the Pico up to 10 MHz (16 MHz corrupts data). Still open in this round: busy pin (1.4, pin not assigned), VSync message (1.10, task 3), 1.7 and 11.1 grow with each command.
- On the bench Pi: rebuild the Pico 2 firmware (comm now draws: `make spi` should show the test picture on the monitor; also framebuffer.h, `primitives.c`, `cmake/fortuna.cmake` and, since the code review, `comm_pico2.c`, `output_pico_vga.c`, `main.c`, `framebuffer.c` changed; only sdl/test/wasm were built on the PC), then check the new skeleton picture on the monitor.
- Playwright's Chrome is not installed on the PC machine (`npx playwright install chrome`); headless system Chromium works meanwhile.
