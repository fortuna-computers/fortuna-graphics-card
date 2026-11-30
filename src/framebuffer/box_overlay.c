#include "box_overlay.h"

#include <stdio.h>
#include <stdlib.h>

// See pointer.c: on the Pico the overlay runs in the video interrupt.
#if FORTUNA_PICO
#define TIME_CRITICAL [[gnu::section(".time_critical.fb_box")]]
#else
#define TIME_CRITICAL
#endif

enum { STRIP_ROWS = 12, MAX_LITERAL = 128, MIN_RUN = 2, MAX_RUN = 129 };

static size_t run_length(const uint8_t *src, size_t n)
{
    size_t len = 1;
    while (len < n && len < MAX_RUN && src[len] == src[0])
        len++;
    return len;
}

// Encodes n bytes into out (null: only counts). Returns the encoded size.
static size_t pack_row(const uint8_t *src, size_t n, uint8_t *out)
{
    size_t size = 0;
    size_t i = 0;
    while (i < n) {
        size_t run = run_length(src + i, n - i);
        if (run >= MIN_RUN) {
            if (out != nullptr) {
                out[size] = (uint8_t)(run + 126);
                out[size + 1] = src[i];
            }
            size += 2;
            i += run;
            continue;
        }
        size_t start = i;   // literals up to the next run (or the limit)
        while (i < n && i - start < MAX_LITERAL && run_length(src + i, n - i) < MIN_RUN)
            i++;
        size_t len = i - start;
        if (out != nullptr) {
            out[size] = (uint8_t)(len - 1);
            for (size_t k = 0; k < len; k++)
                out[size + 1 + k] = src[start + k];
        }
        size += 1 + len;
    }
    return size;
}

// Paints the picture strip by strip and packs each row: counting only
// (data null), or into data with each row's offset in row_start.
static size_t pack_picture(Framebuffer *strip, int height, FbBoxPainter paint, void *context,
                           uint8_t *data, uint16_t *row_start)
{
    size_t size = 0;
    for (int top = 0; top < height; top += STRIP_ROWS) {
        fb_clear(strip, 0);
        paint(strip, top, context);
        for (int r = 0; r < STRIP_ROWS && top + r < height; r++) {
            if (row_start != nullptr)
                row_start[top + r] = (uint16_t)size;
            size += pack_row(strip->pixels + r * strip->stride, (size_t)strip->stride,
                             data == nullptr ? nullptr : data + size);
        }
    }
    return size;
}

bool fb_box_show(Framebuffer *fb, int width, int height, FbBoxPainter paint, void *context)
{
    fb_box_hide(fb);
    if (width <= 0 || width % 8 != 0 || height <= 0 || height > FB_MAX_HEIGHT) {
        fprintf(stderr, "framebuffer: bad box overlay size %dx%d\n", width, height);
        return false;
    }
    Framebuffer strip = {};
    if (!fb_init(&strip, width, STRIP_ROWS))
        return false;
    size_t size = pack_picture(&strip, height, paint, context, nullptr, nullptr);
    uint16_t *row_start = malloc((size_t)height * sizeof *row_start);
    uint8_t *data = size <= UINT16_MAX + (size_t)1 ? malloc(size) : nullptr;
    if (row_start == nullptr || data == nullptr) {
        fprintf(stderr, "framebuffer: no memory for the box overlay (%zu bytes)\n", size);
        free(row_start);
        free(data);
        fb_free(&strip);
        return false;
    }
    pack_picture(&strip, height, paint, context, data, row_start);
    fb_free(&strip);
    printf("framebuffer: box overlay %dx%d, %zu bytes (RLE)\n", width, height, size);

    fb->box.width = (int16_t)width;
    fb->box.height = (int16_t)height;
    fb->box.data = data;
    fb->box.row_start = row_start;
    atomic_store_explicit(&fb->box.on, true, memory_order_release);
    return true;
}

void fb_box_hide(Framebuffer *fb)
{
    // Turned off first: the video interrupt runs on this core, so once the
    // flag is down it can't be in the middle of reading the picture.
    atomic_store_explicit(&fb->box.on, false, memory_order_release);
    free(fb->box.data);
    free(fb->box.row_start);
    fb->box.data = nullptr;
    fb->box.row_start = nullptr;
}

TIME_CRITICAL
void fb_box_overlay_row(const Framebuffer *fb, int row, uint8_t *row_copy)
{
    if (!fb_box_on_row(fb, row))
        return;
    const uint8_t *src = fb->box.data + fb->box.row_start[row - fb_box_y(fb)];
    uint8_t *dst = row_copy + fb_box_x(fb) * FORTUNA_BPP / 8;
    int n = fb->box.width * FORTUNA_BPP / 8;
    while (n > 0) {
        int c = *src++;
        if (c < MAX_LITERAL) {
            for (int k = 0; k <= c; k++)
                *dst++ = *src++;
            n -= c + 1;
        } else {
            uint8_t value = *src++;
            for (int k = 0; k < c - 126; k++)
                *dst++ = value;
            n -= c - 126;
        }
    }
}
