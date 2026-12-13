// Copying packed pixels (two per byte, FVB format 0 layout) into the
// framebuffer: the base of image drawing and raw pixels.
#include "framebuffer.h"

#include <string.h>

static inline uint8_t packed_pixel(const uint8_t *src, int i)
{
    uint8_t byte = src[i / 2];
    return i % 2 == 0 ? byte >> 4 : byte & 0x0F;
}

// Source pixels [from, from + n) to screen pixels [dst, dst + n) of row y,
// already clipped.
static void copy_run(Framebuffer *fb, int dst, int y, const uint8_t *src, int from, int n,
                     uint8_t transparent)
{
    if (n <= 0)
        return;
    if (transparent > 15 && dst % 2 == from % 2) {
        // Same nibble alignment and nothing to skip: whole bytes copy.
        fb_count_pixels(fb, (uint64_t)n);
        if (dst % 2 == 1) {
            fb_write_pixel(fb, dst++, y, packed_pixel(src, from++));
            n--;
        }
        int bytes = n / 2;
        memcpy(&fb->pixels[y * fb->stride + dst / 2], &src[from / 2], (size_t)bytes);
        dst += bytes * 2;
        from += bytes * 2;
        if (n % 2 == 1)
            fb_write_pixel(fb, dst, y, packed_pixel(src, from));
        return;
    }
    if (transparent > 15) {
        // Nibbles differ: each byte written takes the low nibble of one
        // source byte and the high nibble of the next (a window's swap
        // copies whole client areas this way, so it must be quick).
        fb_count_pixels(fb, (uint64_t)n);
        if (dst % 2 == 1) {
            fb_write_pixel(fb, dst++, y, packed_pixel(src, from++));
            n--;
        }
        uint8_t *out = &fb->pixels[y * fb->stride + dst / 2];
        const uint8_t *in = &src[from / 2];   // pixel `from` is in[0]'s low nibble
        int bytes = n / 2;
        for (int i = 0; i < bytes; i++)
            out[i] = (uint8_t)(in[i] << 4 | in[i + 1] >> 4);
        if (n % 2 == 1)
            fb_write_pixel(fb, dst + 2 * bytes, y, packed_pixel(src, from + 2 * bytes));
        return;
    }
    for (int i = 0; i < n; i++) {
        uint8_t c = packed_pixel(src, from + i);
        if (c != transparent) {
            fb_count_pixels(fb, 1);
            fb_write_pixel(fb, dst + i, y, c);
        }
    }
}

void fb_draw_packed(Framebuffer *fb, int16_t x, int16_t y, const uint8_t *src, int first_pixel,
                    int count, uint8_t transparent)
{
    const FbRect *v = &fb->clip.view;
    if (y < v->top || y >= v->bottom || count <= 0)
        return;
    // Visible part: source pixels [start, end) land at x + start ...
    int start = x < v->left ? v->left - x : 0;
    int end = x + count > v->right ? v->right - x : count;
    if (start >= end)
        return;
    int dst = x + start + fb->clip.dx;   // on screen
    int from = first_pixel + start;
    int n = end - start;
    int sy = y + fb->clip.dy;
    if (fb->clip.boxes == nullptr) {
        copy_run(fb, dst, sy, src, from, n, transparent);
        return;
    }
    for (int i = 0; i < fb->clip.count; i++) {
        const FbRect *b = &fb->clip.boxes[i];
        if (sy < b->top || sy >= b->bottom)
            continue;
        int a = dst > b->left ? dst : b->left;
        int z = dst + n < b->right ? dst + n : b->right;
        copy_run(fb, a, sy, src, from + (a - dst), z - a, transparent);
    }
}
