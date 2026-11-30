# Output module (video, virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [done](../tasks-done.md) section 3, [tasks](../tasks.md) section 14.

- Implementation chosen when building the firmware: VGA on Pico 2, DVI on Pico 2, SDL window on PC, or a custom output for another microcontroller, following a common interface.
- Reads from the framebuffer and draws.
- How the framebuffer is read is up to each output implementation: VGA reads it directly while drawing (via PIO), while DVI is better off building a whole line at a time, applying the palette.
- VGA on the Pico 2: reuse Andre's existing VGA implementation from version 1, which is already well optimized; it only needs to be adapted to the output module interface.
- Output module interface: report supported resolutions, start at a given resolution, notify the rest of the system at each VSync (used to swap buffers), and drive the bell.
- The host connector's VSync pin is wired directly to the VGA VSync line; the microcontroller does not drive it. (A DVI output would have no separate VSync line, so the firmware would have to generate it there.)
- Visual emulator window: opens at scale 2 (1280x960) by default; the scale is a command-line parameter of the emulator and accepts fractional values such as 1.5 (960x720). With fractional scales and nearest-neighbor filtering, pixels come out slightly uneven in width. The window can be resized, keeping the aspect ratio, using SDL3's built-in scaling (logical presentation). The picture is softened horizontally by default, like a VGA monitor (each row stretched to 1280 samples and blurred with a [1 2 1] kernel; rows stay crisp); `--sharp` shows crisp pixels. Screenshots are always sharp, at the framebuffer's resolution.
- 16:9 monitors (tasks 14.3, 14.4): VGA signal 848x480 @ 60 Hz (VESA DMT: 33.75 MHz pixel clock, 1088x517 total, both syncs positive). Native mode uses the full width: framebuffer resolutions **848x480**, **848x240** (lines doubled) and **424x240** (pixels and lines doubled), the 16:9 counterparts of 640x480, 640x240 and 320x240. Pillar mode shows the existing 4:3 resolutions (640x480, 640x240, 320x240) on the same signal, centered with 104 black pixels on each side; the black bars come from the output, so the framebuffer and its memory are the same as on a 4:3 signal (double buffer included). Memory: 848x480 needs 199 KB single and 398 KB double; with the framebuffer freed the Pico's heap is about 445 KB, so every mode fits double-buffered (about 30 KB left for slots at 848x480 double). Monitor shape: command 0x02 or the setup menu's "Aspect ratio" item (protocol.md); `output_aspect` / `output_set_aspect` in the output interface, shared rules in `src/output/aspect.h`.
- Pico VGA timing: system clock 201.6 MHz (set in `platforms/pico2/CMakeLists.txt`), a whole multiple of both pixel clocks: 25.2 MHz for 640x480 (8 clocks per pixel) and 33.6 MHz for 848x480 (6 clocks per pixel; 33.75 nominal, 59.7 Hz). One RGB program per signal (4 cycles per pixel on 640x480, 3 on 848x480; autopull was tried and costs a stall cycle per byte), at clock divider 2, or 4 for the doubled-pixel modes; the pillar's left bar is a counted wait. hsync/vsync counters are loaded from C, so the signal is data (`signals[]` in `output_pico_vga.c`); positive syncs invert the pads.
- Visual emulator screenshot: Ctrl+Shift+F11 (Ctrl+Shift+F12 until 2026-11-30, now the RAM map) saves the current framebuffer as a PNG, at native resolution, for documentation and bug reports.

## Related

- Mouse pointer image: [framebuffer.md](framebuffer.md)
- Emulators: [overview.md § Emulators](../overview.md#emulators)
