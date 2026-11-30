// SDL visual emulator extras on top of output.h.
#pragma once

#include <SDL3/SDL.h>

// Window scale over the screen, 640x480 or 848x480 (1.5 = 960x720 on 4:3). Fractional scales
// make pixels slightly uneven in width (nearest-neighbor filtering).
#define OUTPUT_SDL_DEFAULT_SCALE 2.0f
#define OUTPUT_SDL_MIN_SCALE 0.5f
#define OUTPUT_SDL_MAX_SCALE 8.0f

// Call before output_start. scale: initial window size (the window can be
// resized afterwards, keeping the aspect ratio). sharp: show the pixels
// crisp, without the VGA-like horizontal softening. screenshot_dir: where
// Ctrl+Shift+F11 saves screenshots; kept, not copied.
void output_sdl_configure(float scale, bool sharp, const char *screenshot_dir);

// Main thread: where the framebuffer's picture sits in the renderer's logical
// presentation (the screen, 640x480 or 848x480): all of it, or the part
// between the pillar bars (a 4:3 resolution on a 16:9 monitor). The input
// maps the mouse through it.
void output_sdl_picture(SDL_FRect *rect);
