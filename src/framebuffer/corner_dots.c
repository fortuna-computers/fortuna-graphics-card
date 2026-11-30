#include "corner_dots.h"

// See pointer.c: on the Pico the overlay runs in the video interrupt.
#if FORTUNA_PICO
#define TIME_CRITICAL [[gnu::section(".time_critical.fb_corner_dots")]]
#else
#define TIME_CRITICAL
#endif

enum { BLACK = 0x0 };

TIME_CRITICAL
static void put(uint8_t *row_copy, int x, uint8_t color)
{
    uint8_t *byte = &row_copy[x / 2];
    if (x % 2 == 0)
        *byte = (uint8_t)((*byte & 0x0F) | color << 4);
    else
        *byte = (uint8_t)((*byte & 0xF0) | color);
}

TIME_CRITICAL
static void dot_if_black(uint8_t *row_copy, int x)
{
    uint8_t pixel = x % 2 == 0 ? row_copy[x / 2] >> 4 : row_copy[x / 2] & 0x0F;
    if (pixel == BLACK)
        put(row_copy, x, FB_CORNER_DOT_COLOR);
}

// The edge frame: the whole top and bottom rows, the first and last pixel
// of every other row. A row's padding nibble (odd width) may turn white too;
// it is never shown.
TIME_CRITICAL
static void edge_frame_row(const Framebuffer *fb, int row, uint8_t *row_copy)
{
    if (row == 0 || row == fb->height - 1) {
        for (int i = 0; i < fb->stride; i++)   // not memset: it may live in flash
            row_copy[i] = FB_EDGE_FRAME_COLOR * 0x11;
        return;
    }
    put(row_copy, 0, FB_EDGE_FRAME_COLOR);
    put(row_copy, fb->width - 1, FB_EDGE_FRAME_COLOR);
}

TIME_CRITICAL
void fb_corner_dots_overlay_row(const Framebuffer *fb, int row, uint8_t *row_copy)
{
    if (fb_edge_frame_shown(fb)) {
        edge_frame_row(fb, row, row_copy);
        return;
    }
    if (!fb_corner_dots_on_row(fb, row))
        return;
    dot_if_black(row_copy, 0);
    dot_if_black(row_copy, fb->width - 1);
}
