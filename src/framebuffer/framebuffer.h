// Framebuffer: 4 bpp, two pixels per byte, first pixel in the high nibble,
// row by row (same layout as FVB format 0).
//
// The pixel format is fixed per binary (FORTUNA_BPP, set in CMake), so pixel
// access is inline with no function pointers. Coordinates are signed 16-bit;
// everything is clipped to the framebuffer bounds, so drawing partly or
// entirely off-screen is allowed. Colors are masked to the low 4 bits.
//
// fb_init/fb_free are still the walking-skeleton allocation API; resolutions
// and allocation on mode switch are task 6.4 (see doc/OPEN_QUESTIONS.md).
#pragma once

#include <stdint.h>

#if FORTUNA_BPP != 4
#error "Only FORTUNA_BPP=4 is supported"
#endif

typedef struct {
    int16_t width;
    int16_t height;
    int stride;        // bytes per row
    uint8_t *pixels;
} Framebuffer;

// Allocates a cleared (color 0) framebuffer. Returns false on bad size or
// out of memory, leaving fb empty.
bool fb_init(Framebuffer *fb, int width, int height);
void fb_free(Framebuffer *fb);

static inline bool fb_inside(const Framebuffer *fb, int x, int y)
{
    return x >= 0 && y >= 0 && x < fb->width && y < fb->height;
}

static inline void fb_set_pixel(Framebuffer *fb, int16_t x, int16_t y, uint8_t color)
{
    if (!fb_inside(fb, x, y))
        return;
    color &= 0x0F;
    uint8_t *byte = &fb->pixels[y * fb->stride + x / 2];
    if (x % 2 == 0)
        *byte = (uint8_t)((*byte & 0x0F) | (color << 4));
    else
        *byte = (uint8_t)((*byte & 0xF0) | color);
}

// Pixels outside the framebuffer read as 0.
static inline uint8_t fb_get_pixel(const Framebuffer *fb, int16_t x, int16_t y)
{
    if (!fb_inside(fb, x, y))
        return 0;
    uint8_t byte = fb->pixels[y * fb->stride + x / 2];
    return x % 2 == 0 ? byte >> 4 : byte & 0x0F;
}

// Horizontal line from (x, y) rightwards, len pixels; len <= 0 draws nothing.
// Works on whole bytes; the base of fills, clear and filled shapes.
void fb_hline(Framebuffer *fb, int16_t x, int16_t y, int16_t len, uint8_t color);
