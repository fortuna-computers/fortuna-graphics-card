#include "framebuffer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FB_MAX_WIDTH = 640, FB_MAX_HEIGHT = 480 };

bool fb_init(Framebuffer *fb, int width, int height)
{
    *fb = (Framebuffer){0};
    if (width <= 0 || height <= 0 || width > FB_MAX_WIDTH || height > FB_MAX_HEIGHT) {
        fprintf(stderr, "framebuffer: bad size %dx%d (1x1..%dx%d)\n", width, height,
                FB_MAX_WIDTH, FB_MAX_HEIGHT);
        return false;
    }
    int stride = (width + 1) / 2;
    size_t size = (size_t)stride * (size_t)height;
    uint8_t *pixels = calloc(size, 1);
    if (pixels == nullptr) {
        fprintf(stderr, "framebuffer: out of memory for %dx%d (%zu bytes)\n", width, height, size);
        return false;
    }
    *fb = (Framebuffer){
        .width = (int16_t)width, .height = (int16_t)height, .stride = stride, .pixels = pixels
    };
    return true;
}

void fb_free(Framebuffer *fb)
{
    free(fb->pixels);
    *fb = (Framebuffer){0};
}

void fb_hline(Framebuffer *fb, int16_t x, int16_t y, int16_t len, uint8_t color)
{
    // int arithmetic: x + len can exceed the int16_t range.
    int first = x < 0 ? 0 : x;
    int end = x + len < fb->width ? x + len : fb->width;   // exclusive
    if (y < 0 || y >= fb->height || first >= end)
        return;

    uint8_t *row = &fb->pixels[y * fb->stride];
    if (first % 2 == 1)
        fb_set_pixel(fb, (int16_t)first++, y, color);
    if (end % 2 == 1)
        fb_set_pixel(fb, (int16_t)--end, y, color);
    if (first < end) {
        memset(&row[first / 2], (color & 0x0F) * 0x11, (size_t)(end - first) / 2);
        fb_count_pixels(fb, (uint64_t)(end - first));
    }
}
