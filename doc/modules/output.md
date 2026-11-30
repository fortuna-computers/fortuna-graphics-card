# Output module (video, virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [done](../tasks-done.md) section 3, [tasks](../tasks.md) section 14.

- Implementation chosen when building the firmware: VGA on Pico 2, DVI on Pico 2, SDL window on PC, or a custom output for another microcontroller, following a common interface.
- Reads from the framebuffer and draws.
- How the framebuffer is read is up to each output implementation: VGA reads it directly while drawing (via PIO), while DVI is better off building a whole line at a time, applying the palette.
- VGA on the Pico 2: reuse Andre's existing VGA implementation from version 1, which is already well optimized; it only needs to be adapted to the output module interface.
- Output module interface: report supported resolutions, start at a given resolution, notify the rest of the system at each VSync (used to swap buffers), and drive the bell.
- The host connector's VSync pin is wired directly to the VGA VSync line; the microcontroller does not drive it. (A DVI output would have no separate VSync line, so the firmware would have to generate it there.)
- Visual emulator window: opens at scale 2 (1280x960) by default; the scale is a command-line parameter of the emulator and accepts fractional values such as 1.5 (960x720). With fractional scales and nearest-neighbor filtering, pixels come out slightly uneven in width. The window can be resized, keeping the aspect ratio, using SDL3's built-in scaling (logical presentation). The picture is softened horizontally by default, like a VGA monitor (each row stretched to 1280 samples and blurred with a [1 2 1] kernel; rows stay crisp); `--sharp` shows crisp pixels. Screenshots are always sharp, at the framebuffer's resolution.
- Visual emulator screenshot: Ctrl+Shift+F11 (Ctrl+Shift+F12 until 2026-11-30, now the RAM map) saves the current framebuffer as a PNG, at native resolution, for documentation and bug reports.

## Related

- Mouse pointer image: [framebuffer.md](framebuffer.md)
- Emulators: [overview.md § Emulators](../overview.md#emulators)
