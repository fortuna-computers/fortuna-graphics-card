# Status

## Done

- Requirements split per module (`overview.md`, `protocol.md`, `modules/*.md`); task list numbered (`tasks.md`).
- `CLAUDE.md` created; layout, dependencies, branching and image-spec gaps decided (see `DECISIONS.md`).
- Task 10.1 done: the walking skeleton builds and runs on all four targets: SDL visual emulator, test emulator (`tests/test_skeleton`, PNG + hex capture), WebAssembly (checked in headless Chromium) and Pico 2 with VGA (flashed over SWD on the bench Pi, test picture checked on the monitor). Commands in `CLAUDE.md` § Build and test. Framebuffer/output interfaces are provisional (`OPEN_QUESTIONS.md`).
- Pico VGA output (`src/output/pico_vga/`): 640x480-only port of fortuna-vga's driver. Pointer, FPS overlay and 320/640x240 modes are not ported yet (tasks 3.2, 3.3).
- Palette switched to the fortuna-vga DAC (bit 3 red, bits 2..1 green, bit 0 blue).

## Next

- Andre picks the next task.
- On the PC: pull and run `make test` (the palette and `cmake/fortuna.cmake` changed; SDL3 isn't installed on the bench Pi, so the PC tests weren't run there).
- The Pico firmware has USB stdio on; it goes away when TinyUSB host mode arrives (task 2), leaving UART0 stdio.
- Playwright's Chrome is not installed on the PC machine (`npx playwright install chrome`); headless system Chromium works meanwhile.
