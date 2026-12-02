// Scroll (command 0x2E, and the terminal's scrolls): moves the contents of the
// buffer being drawn, then fills the exposed area through fb_hline.
//
// Vertical scrolling moves whole rows in one memmove. Horizontal scrolling
// moves each row: an even offset is a byte move, an odd one must also shift
// every byte by half a byte (one pixel).
//
// fb_copy_rects copies rectangles inside the buffer (GUI mode's window moves).
#include "framebuffer.h"

#include <stdio.h>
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

// Copies n pixels from (sx, sy) to (tx, ty), all inside the framebuffer.
// Within one row the copy runs away from the destination, so overlapping
// spans work. When both ends share their nibble position the middle is a
// byte move and only the edge pixels go one by one.
static void copy_span(Framebuffer *fb, int sx, int sy, int tx, int ty, int n)
{
    fb_count_pixels(fb, (uint64_t)n);
    if (sx % 2 == tx % 2) {
        int head = sx % 2;                 // a lone low nibble at the start
        int body = (n - head) / 2;         // whole bytes after it
        int tail = (n - head) % 2;         // a lone high nibble at the end
        uint8_t first = fb_get_pixel(fb, (int16_t)sx, (int16_t)sy);
        uint8_t last = fb_get_pixel(fb, (int16_t)(sx + n - 1), (int16_t)sy);
        memmove(&fb->pixels[ty * fb->stride + (tx + head) / 2],
                &fb->pixels[sy * fb->stride + (sx + head) / 2], (size_t)body);
        if (head)
            fb_write_pixel(fb, tx, ty, first);
        if (tail)
            fb_write_pixel(fb, tx + n - 1, ty, last);
        return;
    }
    if (sy == ty && tx > sx) {
        for (int i = n - 1; i >= 0; i--)
            fb_write_pixel(fb, tx + i, ty, fb_get_pixel(fb, (int16_t)(sx + i), (int16_t)sy));
    } else {
        for (int i = 0; i < n; i++)
            fb_write_pixel(fb, tx + i, ty, fb_get_pixel(fb, (int16_t)(sx + i), (int16_t)sy));
    }
}

static bool rect_inside(const Framebuffer *fb, FbRect r)
{
    return r.left >= 0 && r.top >= 0 && r.right <= fb->width && r.bottom <= fb->height
           && r.left <= r.right && r.top <= r.bottom;
}

bool fb_copy_rects(Framebuffer *fb, const FbRect *boxes, int count, int16_t dx, int16_t dy)
{
    if (count > FB_COPY_MAX_RECTS) {
        fprintf(stderr, "fb: copy of %d rectangles refused (at most %d)\n", count,
                FB_COPY_MAX_RECTS);
        return false;
    }
    int top = fb->height, bottom = 0;
    for (int k = 0; k < count; k++) {
        FbRect b = boxes[k];
        FbRect to = { (int16_t)(b.left + dx), (int16_t)(b.top + dy), (int16_t)(b.right + dx),
                      (int16_t)(b.bottom + dy) };
        if (!rect_inside(fb, b) || !rect_inside(fb, to)) {
            fprintf(stderr, "fb: copy refused: %d,%d-%d,%d by %d,%d leaves the framebuffer\n",
                    b.left, b.top, b.right, b.bottom, dx, dy);
            return false;
        }
        top = b.top < top ? b.top : top;
        bottom = b.bottom > bottom ? b.bottom : bottom;
    }

    // Pieces of a row, leftmost first; taken rightmost first when moving
    // right, so a piece never lands on one not read yet.
    int order[FB_COPY_MAX_RECTS];
    for (int k = 0; k < count; k++) {
        int at = k;
        while (at > 0 && boxes[order[at - 1]].left > boxes[k].left) {
            order[at] = order[at - 1];
            at--;
        }
        order[at] = k;
    }
    // Rows: moving down, the bottom row first, so a row is read before the
    // rows above it land on it.
    int step = dy > 0 ? -1 : 1;
    int first = dy > 0 ? bottom - 1 : top;
    for (int y = first; y >= top && y < bottom; y += step) {
        for (int i = 0; i < count; i++) {
            const FbRect *b = &boxes[order[dx > 0 ? count - 1 - i : i]];
            if (y >= b->top && y < b->bottom && b->right > b->left)
                copy_span(fb, b->left, y, b->left + dx, y + dy, b->right - b->left);
        }
    }
    return true;
}
