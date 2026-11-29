# Framebuffer module (core, final)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [done](../tasks-done.md) section 6.

- Binary data array that receives drawing commands.
- Version 1: 4 bits per pixel (16 colors). Future: 8 bits per pixel.
- Resolutions: up to 640x480; also 640x240 and 320x240.
- Memory: 640x480 at 4 bpp ≈ 150 KB; 320x240 ≈ 38 KB.
- Optional double buffering at lower resolutions, depending on the microcontroller.
- Surfaces ("sub-framebuffers"): the main framebuffer is surface 0; others can be created for sprites, windows, etc. Each declares a transparent color (version 2).
- Mouse pointer: fixed image, part of the implementation. The framebuffer owns the image but does not draw it: the output module queries the framebuffer directly (not via bytecodes) and draws the pointer on top.
- FPS overlay (`src/framebuffer/fps.{h,c}`, command 0x2D): the framebuffer counts the swaps `fb_vsync` carries out; every output calls `fb_fps_vsync` at each VSync, which every 60 VSyncs turns the count into the shown value and renders "NNN FPS" into a small bitmap (`FbFps` in the framebuffer). Outputs draw it like the pointer, on a copy of each row it covers (`fb_fps_on_row`, `fb_fps_overlay_row`), top-right corner, white on black. The characters are copied from the built-in 7x14 font into RAM when it is turned on, so on the Pico the video interrupt reads no flash. It never touches the pixels (screenshots don't show it; the test emulator's capture does, like the pointer).
- Palette: fixed for now (set by the resistors on VGA; on DVI, the same palette via a software table). Future: configurable palettes, multiple palettes and color cycling.

Framebuffer design:

- Memory layout: same as FVB format 0 — two pixels per byte, first pixel in the upper 4 bits, row by row. Copying an uncompressed FVB image is close to a straight memory copy.
- Written in C: the framebuffer owns the raw pixel data as a `uint8_t` array. The pixel format (4 bpp now, 8 bpp later) is fixed per binary by the CMake setting `FORTUNA_BPP`; a binary never switches format at run time. So setting and reading a pixel (`fb_set_pixel`, `fb_get_pixel`) are `static inline` functions with no function pointers, as fast as possible.
- All primitives are built on the pixel functions and the horizontal line (`fb_hline(fb, x, y, len, color)`); fills, filled shapes, clear and scroll go through the horizontal line, which works on whole bytes.
- Clipping: coordinates are signed 16-bit; `fb_set_pixel` and `fb_hline` clip to the framebuffer bounds (no clip rectangle). Reading outside returns 0. Colors are masked to the low 4 bits; the SPI dispatcher validates colors at the protocol boundary.
- Primitives (`src/framebuffer/primitives.c`): `fb_clear`, `fb_line`, `fb_rect`/`fb_fill_rect`, `fb_circle`/`fb_fill_circle`, `fb_polyline`, `fb_fill_polygon` (with `FbPoint` points). Outline and fill are separate functions; the SPI dispatcher picks one from the protocol's `filled` byte. Pixel lists (0x22/0x23) are loops of `fb_set_pixel` in the dispatcher, since their points arrive one by one.
- Shape rules: line endpoints are both drawn, and a line and its reverse draw the same pixels. Each filled shape covers its outline's pixels plus the interior. Filled polygons use the even-odd rule and close automatically. Sizes (width, height, radius) are unsigned 16-bit, like the protocol's: width or height 0 draws nothing; radius 0 is one pixel. Filled polygons take at most `FB_MAX_POLYGON_POINTS` (256) points, using a static scratch buffer (no malloc while drawing); `fb_fill_polygon` returns false above that.
- Double buffering: the framebuffer holds two arrays and an index saying which one is on screen; `pixels` always points at the one being drawn, so the pixel functions and primitives never know which. Swap buffers (`fb_request_swap`, command 0x2C) flips at the next VSync: the output calls `fb_vsync` there. Until then the dispatcher runs no more commands, since they would draw into the buffer about to be shown. With a single buffer the request only waits for the VSync. The buffer drawn after a swap holds the frame before last (not cleared).
- Memory is allocated on demand when the mode is switched (`fb_set_mode(fb, resolution, double_buffer)`), sized for the chosen resolution and buffering; the previous buffers are freed first. If the new mode doesn't fit, the old one is allocated again (cleared). `fb_init(fb, w, h)` makes a single buffer of any size, for tests and tools.
- The mode switch runs on the output's side (`output_set_mode`), between two frames, so the video never reads freed memory.
- A mode switch clears everything: uploaded images and fonts are removed from their slots (built-in fonts remain). This also keeps memory from fragmenting.
- Terminal mode also draws into the framebuffer, at the resolution chosen in the setup menu, using the same drawing functions as graphics mode. The output module works the same in every mode. (A classic text mode rendered by the output would save memory but force every output to understand fonts.)
- Scroll (`fb_scroll(fb, dx, dy, bg)`, `src/framebuffer/scroll.c`): shifts the whole buffer being drawn, with command 0x2E's signs (positive dx = contents move left, positive dy = up); the exposed area is filled with `bg` through `fb_hline`, and offsets at or beyond the size fill everything. Vertical = one `memmove` of whole rows; horizontal moves each row (even dx = byte move, odd dx = half-byte shift of every byte). Used by the terminal to scroll quickly; also SPI command 0x2E.

- Packed pixels (`fb_draw_packed`, `src/framebuffer/blit.c`): draws a run of pixels packed like the framebuffer (from any source nibble), skipping a transparent color; with none and the same nibble alignment it copies whole bytes. Images (0x29/0x2A) and raw pixels (0x2B) draw through it.
- Slot memory (`src/framebuffer/slot_memory.{h,c}`): one contiguous arena for uploaded images and fonts, taken from the heap by `slot_memory_claim()` at start (`comm_init`) and after every mode switch, and given back by `slot_memory_release()` before the framebuffer is reallocated (slots are emptied first). `slot_alloc(&owner, size)` is first-fit (each chunk has a header with its size and owner; freed neighbors merge), `slot_free(&owner)`. Each block has one owner pointer (e.g. an image slot's entry), so `slot_defragment()` (command 0xF4, task 6.8) slides the blocks to the start of the arena with `memmove` and updates the owners; uploaded fonts re-point their `Font` in `fonts_get`. The info query reports `slot_available()` (sum of what each free gap holds) and `slot_largest_free()` on every platform. Arena size: `FORTUNA_SLOT_BUDGET` in the emulators (a Pico 2's free memory at 640x480 single, 346112 bytes); on the Pico (budget 0) the largest block malloc gives, found by bisection, minus `FORTUNA_HEAP_RESERVE` (16 KB) for other mallocs.

## Related

- SPI drawing commands: [protocol.md § Framebuffer drawing](../protocol.md#framebuffer-drawing)
- FVB format 0 layout: [images.md § FVB](images.md#image-format--fvb-fortuna-vga-bitmap)
