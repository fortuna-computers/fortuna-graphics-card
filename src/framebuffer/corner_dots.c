#include "corner_dots.h"

// See pointer.c: on the Pico the overlay runs in the video interrupt.
#if FORTUNA_PICO
#define TIME_CRITICAL [[gnu::section(".time_critical.fb_corner_dots")]]
#else
#define TIME_CRITICAL
#endif

enum { BLACK = 0x0 };

TIME_CRITICAL
static void dot_if_black(uint8_t *row_copy, int x)
{
    uint8_t *byte = &row_copy[x / 2];
    if (x % 2 == 0) {
        if (*byte >> 4 == BLACK)
            *byte = (uint8_t)((*byte & 0x0F) | FB_CORNER_DOT_COLOR << 4);
    } else if ((*byte & 0x0F) == BLACK) {
        *byte = (uint8_t)((*byte & 0xF0) | FB_CORNER_DOT_COLOR);
    }
}

TIME_CRITICAL
void fb_corner_dots_overlay_row(const Framebuffer *fb, int row, uint8_t *row_copy)
{
    if (!fb_corner_dots_on_row(fb, row))
        return;
    dot_if_black(row_copy, 0);
    dot_if_black(row_copy, fb->width - 1);
}
