// Copying packed pixels (two per byte, FVB format 0 layout) into the
// framebuffer: the base of image drawing and raw pixels.
#include "framebuffer.h"

#include <string.h>

static inline uint8_t packed_pixel(const uint8_t *src, int i)
{
    uint8_t byte = src[i / 2];
    return i % 2 == 0 ? byte >> 4 : byte & 0x0F;
}

void fb_draw_packed(Framebuffer *fb, int16_t x, int16_t y, const uint8_t *src, int first_pixel,
                    int count, uint8_t transparent)
{
    if (y < 0 || y >= fb->height || count <= 0)
        return;
    // Visible part: source pixels [start, end) land at x + start ...
    int start = x < 0 ? -x : 0;
    int end = x + count > fb->width ? fb->width - x : count;
    if (start >= end)
        return;
    int dst = x + start;
    int from = first_pixel + start;
    int n = end - start;

    if (transparent > 15 && dst % 2 == from % 2) {
        // Same nibble alignment and nothing to skip: whole bytes copy.
        if (dst % 2 == 1) {
            fb_set_pixel(fb, (int16_t)dst++, y, packed_pixel(src, from++));
            n--;
        }
        int bytes = n / 2;
        memcpy(&fb->pixels[y * fb->stride + dst / 2], &src[from / 2], (size_t)bytes);
        fb_count_pixels(fb, (uint64_t)bytes * 2);
        dst += bytes * 2;
        from += bytes * 2;
        if (n % 2 == 1)
            fb_set_pixel(fb, (int16_t)dst, y, packed_pixel(src, from));
        return;
    }
    for (int i = 0; i < n; i++) {
        uint8_t c = packed_pixel(src, from + i);
        if (c != transparent)
            fb_set_pixel(fb, (int16_t)(dst + i), y, c);
    }
}
