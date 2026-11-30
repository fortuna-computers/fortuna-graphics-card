#include "framebuffer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static const struct {
    int16_t width, height;
} resolution_sizes[FB_RES_COUNT] = {
    [FB_RES_640X480] = { 640, 480 },
    [FB_RES_640X240] = { 640, 240 },
    [FB_RES_320X240] = { 320, 240 },
    [FB_RES_848X480] = { 848, 480 },
    [FB_RES_848X240] = { 848, 240 },
    [FB_RES_424X240] = { 424, 240 },
};

bool fb_resolution_size(FbResolution resolution, int *width, int *height)
{
    if (resolution < 0 || resolution >= FB_RES_COUNT)
        return false;
    *width = resolution_sizes[resolution].width;
    *height = resolution_sizes[resolution].height;
    return true;
}

static void reset(Framebuffer *fb)
{
    fb->width = 0;
    fb->height = 0;
    fb->stride = 0;
    fb->pixels = nullptr;
    fb->buffers[0] = fb->buffers[1] = nullptr;
    fb->shown = 0;
    fb->resolution = FB_RES_CUSTOM;
    atomic_store(&fb->swap_pending, false);
    // pixels_drawn survives a mode switch: the visual emulator subtracts
    // readings taken before and after a command.
}

// Allocates cleared buffers into an empty fb. Logs and leaves fb empty on
// failure.
static bool allocate(Framebuffer *fb, int width, int height, bool double_buffer)
{
    int stride = (width + 1) / 2;
    size_t size = (size_t)stride * (size_t)height;
    uint8_t *front = calloc(size, 1);
    uint8_t *back = double_buffer && front != nullptr ? calloc(size, 1) : nullptr;
    if (front == nullptr || (double_buffer && back == nullptr)) {
        free(front);
        fprintf(stderr, "framebuffer: out of memory for %dx%d %s buffer (%zu bytes)\n", width,
                height, double_buffer ? "double" : "single", size * (double_buffer ? 2 : 1));
        return false;
    }
    fb->width = (int16_t)width;
    fb->height = (int16_t)height;
    fb->stride = stride;
    fb->buffers[0] = front;
    fb->buffers[1] = back;
    fb->shown = 0;
    fb->pixels = double_buffer ? back : front;
    fb->pointer.x = (int16_t)(width / 2);
    fb->pointer.y = (int16_t)(height / 2);
    return true;
}

bool fb_init(Framebuffer *fb, int width, int height)
{
    reset(fb);
#if FORTUNA_WORK_COUNTERS
    fb->pixels_drawn = 0;
#endif
    if (width <= 0 || height <= 0 || width > FB_MAX_WIDTH || height > FB_MAX_HEIGHT) {
        fprintf(stderr, "framebuffer: bad size %dx%d (1x1..%dx%d)\n", width, height,
                FB_MAX_WIDTH, FB_MAX_HEIGHT);
        return false;
    }
    if (!allocate(fb, width, height, false))
        return false;
    for (int r = 0; r < FB_RES_COUNT; r++)
        if (resolution_sizes[r].width == width && resolution_sizes[r].height == height)
            fb->resolution = (FbResolution)r;
    return true;
}

bool fb_set_mode(Framebuffer *fb, FbResolution resolution, bool double_buffer)
{
    int width, height;
    if (!fb_resolution_size(resolution, &width, &height)) {
        fprintf(stderr, "framebuffer: unknown resolution %d\n", (int)resolution);
        return false;
    }
    int old_width = fb->width, old_height = fb->height;
    bool had_buffers = fb->buffers[0] != nullptr, old_double = fb_is_double(fb);
    FbResolution old_resolution = fb->resolution;

    fb_free(fb);
    if (allocate(fb, width, height, double_buffer)) {
        fb->resolution = resolution;
        return true;
    }
    if (had_buffers && allocate(fb, old_width, old_height, old_double))
        fb->resolution = old_resolution;
    else if (had_buffers)
        fprintf(stderr, "framebuffer: cannot restore the old %dx%d buffers either\n", old_width,
                old_height);
    return false;
}

void fb_free(Framebuffer *fb)
{
    free(fb->buffers[0]);
    free(fb->buffers[1]);
    reset(fb);
}

void fb_request_swap(Framebuffer *fb)
{
    atomic_store_explicit(&fb->swap_pending, true, memory_order_release);
}

void fb_vsync(Framebuffer *fb)
{
    if (!fb_swap_pending(fb))
        return;
    if (fb_is_double(fb)) {
        fb->pixels = fb->buffers[fb->shown];
        fb->shown ^= 1;
    }
    fb->fps.swaps++;
    // Release: Core 0 sees the new `pixels` once it sees the swap done.
    atomic_store_explicit(&fb->swap_pending, false, memory_order_release);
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
