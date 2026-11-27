#include "framebuffer.h"

#include <stdlib.h>

enum { FB_MAX_WIDTH = 640, FB_MAX_HEIGHT = 480 };

bool fb_init(Framebuffer *fb, int width, int height)
{
    *fb = (Framebuffer){0};
    if (width <= 0 || height <= 0 || width > FB_MAX_WIDTH || height > FB_MAX_HEIGHT)
        return false;
    int stride = (width + 1) / 2;
    uint8_t *pixels = calloc((size_t)stride * (size_t)height, 1);
    if (pixels == nullptr)
        return false;
    *fb = (Framebuffer){ .width = width, .height = height, .stride = stride, .pixels = pixels };
    return true;
}

void fb_free(Framebuffer *fb)
{
    free(fb->pixels);
    *fb = (Framebuffer){0};
}

static bool inside(const Framebuffer *fb, int x, int y)
{
    return x >= 0 && y >= 0 && x < fb->width && y < fb->height;
}

void fb_pixel(Framebuffer *fb, int x, int y, uint8_t color)
{
    if (!inside(fb, x, y))
        return;
    uint8_t *byte = &fb->pixels[y * fb->stride + x / 2];
    if (x % 2 == 0)
        *byte = (uint8_t)((*byte & 0x0F) | (color << 4));
    else
        *byte = (uint8_t)((*byte & 0xF0) | (color & 0x0F));
}

uint8_t fb_get_pixel(const Framebuffer *fb, int x, int y)
{
    if (!inside(fb, x, y))
        return 0;
    uint8_t byte = fb->pixels[y * fb->stride + x / 2];
    return x % 2 == 0 ? byte >> 4 : byte & 0x0F;
}
