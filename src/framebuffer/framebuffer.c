#include "framebuffer.h"

#include "band.h"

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
    fb_clip_none(fb);
    fb_band_hide(fb);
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
    fb_clip_none(fb);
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

void fb_clip_none(Framebuffer *fb)
{
    fb->clip = (FbClip){ .view = { 0, 0, fb->width, fb->height } };
}

static int clamp16(int v)
{
    return v < INT16_MIN ? INT16_MIN : v > INT16_MAX ? INT16_MAX : v;
}

void fb_set_clip(Framebuffer *fb, int16_t dx, int16_t dy, const FbRect *boxes, int count)
{
    // Bounds of the boxes on screen, then in drawing coordinates.
    int left = fb->width, top = fb->height, right = 0, bottom = 0;
    for (int i = 0; i < count; i++) {
        left = boxes[i].left < left ? boxes[i].left : left;
        top = boxes[i].top < top ? boxes[i].top : top;
        right = boxes[i].right > right ? boxes[i].right : right;
        bottom = boxes[i].bottom > bottom ? boxes[i].bottom : bottom;
    }
    left = left < 0 ? 0 : left;
    top = top < 0 ? 0 : top;
    right = right > fb->width ? fb->width : right;
    bottom = bottom > fb->height ? fb->height : bottom;
    FbRect view = { 0, 0, 0, 0 };
    if (left < right && top < bottom)
        view = (FbRect){ (int16_t)clamp16(left - dx), (int16_t)clamp16(top - dy),
                         (int16_t)clamp16(right - dx), (int16_t)clamp16(bottom - dy) };
    // One box is the view itself: no box lookups per pixel.
    fb->clip = (FbClip){ .dx = dx, .dy = dy, .view = view,
                         .boxes = count > 1 ? boxes : nullptr, .count = count > 1 ? count : 0 };
}

bool fb_clip_holds(const FbClip *clip, int x, int y)
{
    if (clip->boxes == nullptr)
        return true;
    for (int i = 0; i < clip->count; i++) {
        const FbRect *b = &clip->boxes[i];
        if (x >= b->left && x < b->right && y >= b->top && y < b->bottom)
            return true;
    }
    return false;
}

// Screen pixels [first, end) of row y, already clipped.
static void fill_span(Framebuffer *fb, int first, int end, int y, uint8_t color)
{
    if (first >= end)
        return;
    fb_count_pixels(fb, (uint64_t)(end - first));
    if (first % 2 == 1)
        fb_write_pixel(fb, first++, y, color);
    if (end % 2 == 1 && first < end)
        fb_write_pixel(fb, --end, y, color);
    if (first < end)
        memset(&fb->pixels[y * fb->stride + first / 2], (color & 0x0F) * 0x11,
               (size_t)(end - first) / 2);
}

void fb_hline(Framebuffer *fb, int16_t x, int16_t y, int16_t len, uint8_t color)
{
    // int arithmetic: x + len can exceed the int16_t range.
    const FbRect *v = &fb->clip.view;
    int first = x < v->left ? v->left : x;
    int end = x + len < v->right ? x + len : v->right;   // exclusive
    if (y < v->top || y >= v->bottom || first >= end)
        return;
    first += fb->clip.dx;
    end += fb->clip.dx;
    int sy = y + fb->clip.dy;
    if (fb->clip.boxes == nullptr) {
        fill_span(fb, first, end, sy, color);
        return;
    }
    for (int i = 0; i < fb->clip.count; i++) {
        const FbRect *b = &fb->clip.boxes[i];
        if (sy >= b->top && sy < b->bottom)
            fill_span(fb, first > b->left ? first : b->left, end < b->right ? end : b->right, sy,
                      color);
    }
}
