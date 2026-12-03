// Rubber band: the outline of a rectangle, 1 pixel wide, that the output
// draws inverted (each pixel's color c shows as 15 - c), so it shows on any
// picture. GUI mode draws it while the pointer resizes a window
// (gui.md § Input and focus). Like the pointer, it is a video overlay: the
// output draws it on a copy of each row it crosses and never touches the
// pixels, so drawing goes on underneath and screenshots of the framebuffer
// don't show it.
//
// Threads: Core 0 shows, moves and hides it; the output takes it once per
// frame (fb_band_frame) so a change in the middle of a frame can't tear it.
// The edges may lie off the screen; only what is on it is drawn.
#pragma once

#include "framebuffer.h"

typedef struct {
    FbRect rect;
    bool on;
} FbBandFrame;

// Core 0: shows the band around rect (exclusive right and bottom), or
// moves it there. An empty rect draws nothing.
void fb_band_show(Framebuffer *fb, FbRect rect);

// Core 0: hides the band (nothing happens when it is hidden).
void fb_band_hide(Framebuffer *fb);

// The band as one frame shows it, taken whole.
FbBandFrame fb_band_frame(const Framebuffer *fb);

static inline bool fb_band_on_row(FbBandFrame b, int row)
{
    return b.on && row >= b.rect.top && row < b.rect.bottom && b.rect.left < b.rect.right;
}

// Inverts the band's pixels of framebuffer row `row` in row_copy, a copy of
// that row (fb->stride bytes). Does nothing on rows it doesn't cross. On
// the Pico it runs in the video interrupt, so it lives in RAM there.
void fb_band_overlay_row(const Framebuffer *fb, FbBandFrame b, int row, uint8_t *row_copy);
