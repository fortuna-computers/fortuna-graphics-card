# Status

## Done

- Requirements split per module (`overview.md`, `protocol.md`, `modules/*.md`); task list numbered (`tasks.md`).
- `CLAUDE.md` created; layout, dependencies, branching and image-spec gaps decided (see `DECISIONS.md`).
- Task 10.1, PC side: walking skeleton builds and runs on the SDL visual emulator, the test emulator (`tests/test_skeleton`, PNG + hex capture) and WebAssembly (checked in headless Chromium). Commands in `CLAUDE.md` § Build and test. Framebuffer/output interfaces are provisional (`OPEN_QUESTIONS.md`).

## Next

- Task 10.1, Pico 2 part (on the machine with the Pico SDK): `platforms/pico2/` from `../digital-bench/sample/pico/`, `src/output/pico2/` stand-in output (no VGA yet, e.g. report over stdio). The shared code already cross-compiles with arm-none-eabi-gcc 16 (C23, `-Werror`). Then tick 10.1.
- Playwright's Chrome is not installed on the PC machine (`npx playwright install chrome`); headless system Chromium works meanwhile.
