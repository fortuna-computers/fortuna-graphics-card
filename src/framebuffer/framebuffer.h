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
#if FORTUNA_WORK_COUNTERS
    // Pixels written so far; the visual emulator turns it into the time the
    // Pico would take (comm_sdl.c). Compiled out of the Pico firmware.
    uint64_t pixels_drawn;
#endif
} Framebuffer;

// Allocates a cleared (color 0) framebuffer. Returns false on bad size or
// out of memory, leaving fb empty.
bool fb_init(Framebuffer *fb, int width, int height);
void fb_free(Framebuffer *fb);

static inline bool fb_inside(const Framebuffer *fb, int x, int y)
{
    return x >= 0 && y >= 0 && x < fb->width && y < fb->height;
}

// Adds n written pixels to the work counter, when the build counts them.
static inline void fb_count_pixels(Framebuffer *fb, uint64_t n)
{
#if FORTUNA_WORK_COUNTERS
    fb->pixels_drawn += n;
#else
    (void)fb;
    (void)n;
#endif
}

static inline void fb_set_pixel(Framebuffer *fb, int16_t x, int16_t y, uint8_t color)
{
    if (!fb_inside(fb, x, y))
        return;
    fb_count_pixels(fb, 1);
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

// Drawing primitives (src/framebuffer/primitives.c). All clip to the
// framebuffer bounds. Filled shapes cover exactly their outline's pixels
// plus the interior, so an outline drawn over a fill lines up with it.

typedef struct {
    int16_t x;
    int16_t y;
} FbPoint;

// Filled polygons use a static scratch buffer of this many edge crossings.
enum { FB_MAX_POLYGON_POINTS = 256 };

void fb_clear(Framebuffer *fb, uint8_t color);

// Both endpoints are drawn.
void fb_line(Framebuffer *fb, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color);

// Width or height 0 draws nothing. Sizes are unsigned, like the protocol's,
// so a rectangle can reach from INT16_MIN across the whole screen.
void fb_rect(Framebuffer *fb, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t color);
void fb_fill_rect(Framebuffer *fb, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t color);

// Radius 0 draws one pixel.
void fb_circle(Framebuffer *fb, int16_t cx, int16_t cy, uint16_t r, uint8_t color);
void fb_fill_circle(Framebuffer *fb, int16_t cx, int16_t cy, uint16_t r, uint8_t color);

// Open polyline through the points; one point draws a pixel, none draws nothing.
void fb_polyline(Framebuffer *fb, const FbPoint *points, int count, uint8_t color);

// Filled polygon, even-odd rule; the last point joins the first. Returns
// false and draws nothing when count > FB_MAX_POLYGON_POINTS.
bool fb_fill_polygon(Framebuffer *fb, const FbPoint *points, int count, uint8_t color);
