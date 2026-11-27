# Decisions

- **2026-11-27 — Docs folder:** project docs stay in `doc/`, not `docs/` as the working agreement says. Andre's choice.
- **2026-11-27 — Requirements split:** one file per module in `doc/modules/`, plus `overview.md` (architecture, platforms, tools) and `protocol.md` (SPI interface, shared by several modules). FVB lives in `images.md`, FVF in `fonts.md`. Reason: we work module by module, so each session loads less context.
- **2026-11-27 — Task numbering:** `section.item` (e.g. 6.4); numbers are stable IDs, new tasks are appended.
- **2026-11-27 — Development order:** Andre controls the order of modules and tasks; Claude works on the task named.
- **2026-11-27 — MCP servers:** only GitHub and Playwright are used in this project; all other connectors are off-limits (rule in `CLAUDE.md`).
- **2026-11-27 — Source layout: by module.** `src/<module>/` per module; virtual modules hold `<module>.h` (interface) plus one subfolder per platform (`pico_vga/` or `pico2/`, `sdl/`, `test/`, `wasm/`). `platforms/<target>/` has each target's `main` and CMake; `client/` = host client library, `tools/` = PC tools, `tests/`. Reason: we work module by module, so one module = one folder.
- **2026-11-27 — Slot memory lives in the framebuffer module:** the memory pool for uploaded images and fonts (allocate, free, defragment, free/largest-block stats) is part of the framebuffer, as task 6.8 already says. Andre's choice.
- **2026-11-27 — Tests:** no framework; small test executables with an in-house check macro, registered with CTest.
- **2026-11-27 — PNG/JPG/BMP:** stb_image + stb_image_write, vendored (single headers, public domain).
- **2026-11-27 — Language:** C23 everywhere, including the PC tools (they share format code and the client library). Toolchains checked: GCC 16, Clang 23, arm-none-eabi-gcc 16, Emscripten 6.
- **2026-11-27 — Branching:** commit straight to `master` for now.
- **2026-11-27 — FVB RLE byte:** upper nibble = count − 1, lower nibble = color.
- **2026-11-27 — Image transparency in v1:** 0x29/0x2A skip pixels of the FVB transparent color.
- **2026-11-27 — Advanced image order:** sub-region, then flip, then clockwise rotation; X,Y = top-left of result.
- **2026-11-27 — Demo (0xF0):** runs until reset; no way to leave it.
- **2026-11-27 — Image converter input:** PNG, JPG and BMP (stb_image).
- **2026-11-27 — Keyboard layouts belong to the input module** (used in both terminal and graphics mode); terminal only selects the layout in the setup menu.
