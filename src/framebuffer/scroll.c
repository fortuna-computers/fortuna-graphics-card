// Scroll (command 0x2E, and the terminal's scrolls): moves the contents of the
// buffer being drawn, then fills the exposed area through fb_hline.
//
// Vertical scrolling moves whole rows in one memmove. Horizontal scrolling
// moves each row: an even offset is a byte move, an odd one must also shift
// every byte by half a byte (one pixel).
#include "framebuffer.h"

#include <stdlib.h>
#include <string.h>

// Moves the pixels of one row left by n pixels (0 < n < width). The last
// n pixels keep stale data; the caller fills them.
static void row_left(uint8_t *row, int stride, int n)
{
    int bytes = n / 2;
    if (n % 2 == 0) {
        memmove(row, row + bytes, (size_t)(stride - bytes));
        return;
    }
    // New pixel i is old pixel i + n: low nibble of byte j + bytes, then the
    // high nibble of the byte after it. Reads stay ahead of writes.
    for (int j = 0; j + bytes < stride; j++) {
        uint8_t next = j + bytes + 1 < stride ? row[j + bytes + 1] : 0;
        row[j] = (uint8_t)(row[j + bytes] << 4 | next >> 4);
    }
}

// Moves the pixels of one row right by n pixels (0 < n < width). The first
// n pixels keep stale data; the caller fills them.
static void row_right(uint8_t *row, int stride, int n)
{
    int bytes = n / 2;
    if (n % 2 == 0) {
        memmove(row + bytes, row, (size_t)(stride - bytes));
        return;
    }
    // New pixel i is old pixel i - n: low nibble of byte j - bytes - 1, then
    // the high nibble of byte j - bytes. Walking backwards, reads stay behind.
    for (int j = stride - 1; j - bytes >= 0; j--) {
        uint8_t prev = j - bytes - 1 >= 0 ? row[j - bytes - 1] : 0;
        row[j] = (uint8_t)(prev << 4 | row[j - bytes] >> 4);
    }
}

void fb_scroll(Framebuffer *fb, int16_t dx, int16_t dy, uint8_t bg)
{
    int w = fb->width, h = fb->height;
    // int: abs(INT16_MIN) does not fit in int16_t.
    if (abs(dx) >= w || abs(dy) >= h) {
        fb_clear(fb, bg);
        return;
    }

    // Vertical: rows kept are [keep_top, keep_top + kept) after the move.
    int kept = h - abs(dy);
    int keep_top = dy > 0 ? 0 : -dy;
    if (dy != 0) {
        int from = dy > 0 ? dy : 0;
        memmove(&fb->pixels[keep_top * fb->stride], &fb->pixels[from * fb->stride],
                (size_t)kept * (size_t)fb->stride);
    }

    // Horizontal, on the kept rows only; the exposed rows are filled below.
    if (dx != 0) {
        int fill_x = dx > 0 ? w - dx : 0;
        for (int y = keep_top; y < keep_top + kept; y++) {
            uint8_t *row = &fb->pixels[y * fb->stride];
            if (dx > 0)
                row_left(row, fb->stride, dx);
            else
                row_right(row, fb->stride, -dx);
            // An odd width has a padding nibble that must stay 0.
            if (w % 2 == 1)
                row[fb->stride - 1] &= 0xF0;
            fb_hline(fb, (int16_t)fill_x, (int16_t)y, (int16_t)abs(dx), bg);
        }
    }

    int fill_top = dy > 0 ? kept : 0;
    for (int y = fill_top; y < fill_top + abs(dy); y++)
        fb_hline(fb, 0, (int16_t)y, (int16_t)w, bg);
}
