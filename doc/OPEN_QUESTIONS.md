# Open questions

- **Transparent text background at 8 bpp.** Text command 0x28 uses background color 255 = transparent, but at 8 bpp 255 is a real color. Provisional: keep 255 = transparent in v1 (4 bpp); decide when 8 bpp is designed (protocol version bump). Lives in: `doc/protocol.md` § Framebuffer drawing (0x28).
- **Framebuffer interface.** Provisional: walking-skeleton API (`fb_init`, `fb_free`, `fb_pixel`, `fb_get_pixel`; out-of-range pixels ignored). To be designed in tasks 6.x. Lives in: `src/framebuffer/framebuffer.h`.
- **Output interface.** Provisional: `output_start(fb)`, `output_frame()` (present + wait ~60 Hz; false = quit), `output_stop()`. To be designed in task 3.1. Lives in: `src/output/output.h`.
- **Palette RGB values and order.** Provisional: ANSI order (0 black, 1 red, … 7 light gray, 8–15 bright), standard VGA RGB values; real values depend on the VGA resistors. Lives in: `src/framebuffer/palette.c`.
- **WebAssembly output.** Provisional: plain `<canvas>` via `EM_JS` + `putImageData`, no SDL3 Emscripten port (no extra download, small). Revisit when wasm input/threads arrive (tasks 3.7, 11.3). Lives in: `src/output/wasm/output_wasm.c`, `platforms/wasm/shell.html`.
