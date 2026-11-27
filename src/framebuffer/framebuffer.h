// Framebuffer: 4 bpp, two pixels per byte, first pixel in the high nibble,
// row by row (same layout as FVB format 0).
//
// PROVISIONAL walking-skeleton interface (task 10.1). The real interface is
// designed in tasks 6.x; see doc/OPEN_QUESTIONS.md.
#pragma once

#include <stdint.h>

typedef struct {
    int width;
    int height;
    int stride;        // bytes per row
    uint8_t *pixels;
} Framebuffer;

// Allocates a cleared (color 0) framebuffer. Returns false on bad size or
// out of memory, leaving fb empty.
bool fb_init(Framebuffer *fb, int width, int height);
void fb_free(Framebuffer *fb);

// Pixels outside the framebuffer are ignored (set) or read as 0 (get).
void fb_pixel(Framebuffer *fb, int x, int y, uint8_t color);
uint8_t fb_get_pixel(const Framebuffer *fb, int x, int y);
