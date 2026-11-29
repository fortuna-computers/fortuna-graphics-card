// SDL visual emulator extras on top of output.h.
#pragma once

// Window scale over the 640x480 screen (1.5 = 960x720). Fractional scales
// make pixels slightly uneven in width (nearest-neighbor filtering).
#define OUTPUT_SDL_DEFAULT_SCALE 2.0f
#define OUTPUT_SDL_MIN_SCALE 0.5f
#define OUTPUT_SDL_MAX_SCALE 8.0f

// Call before output_start. scale: initial window size (the window can be
// resized afterwards, keeping the aspect ratio). sharp: show the pixels
// crisp, without the VGA-like horizontal softening. screenshot_dir: where
// Ctrl+Shift+F12 saves screenshots; kept, not copied.
void output_sdl_configure(float scale, bool sharp, const char *screenshot_dir);
