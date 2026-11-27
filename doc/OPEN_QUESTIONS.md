# Open questions

- **Transparent text background at 8 bpp.** Text command 0x28 uses background color 255 = transparent, but at 8 bpp 255 is a real color. Provisional: keep 255 = transparent in v1 (4 bpp); decide when 8 bpp is designed (protocol version bump). Lives in: `doc/protocol.md` § Framebuffer drawing (0x28).
- **Framebuffer allocation.** Pixel access, `fb_hline` and clipping are settled (tasks 6.1, 6.2). Still provisional: `fb_init`/`fb_free` (any size up to 640x480), to be replaced by resolutions and allocation on mode switch in task 6.4. Lives in: `src/framebuffer/framebuffer.h`.
- **Output interface.** Provisional: `output_start(fb)`, `output_frame()` (present + wait ~60 Hz; false = quit), `output_stop()`. To be designed in task 3.1. Lives in: `src/output/output.h`.
- **Terminal ANSI colors → palette.** The palette is now the fortuna-vga DAC order (not ANSI order) and has no grays, so ANSI colors can't map directly as `terminal.md` says. Provisional: a table like fortuna-vga's `ansi_colors` (dark gray → sky blue, light gray → white), to be decided in task 9. Lives in: nowhere yet (task 9).
- **WebAssembly output.** Provisional: plain `<canvas>` via `EM_JS` + `putImageData`, no SDL3 Emscripten port (no extra download, small). Revisit when wasm input/threads arrive (tasks 3.7, 11.3). Lives in: `src/output/wasm/output_wasm.c`, `platforms/wasm/shell.html`.
