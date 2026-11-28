#include "convert.h"

#include "framebuffer/palette.h"
#include "images/fvb.h"

#include <stdio.h>
#include <stdlib.h>

enum { ALPHA_OPAQUE_FROM = 128 };

static int channel(uint32_t color, int c)
{
    return (int)(color >> (16 - 8 * c)) & 0xFF;
}

static uint32_t rgb_at(const uint8_t *p)
{
    return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
}

static bool is_transparent(const uint8_t *p)
{
    return p[3] < ALPHA_OPAQUE_FROM;
}

// Exact card color index for rgb, or -1.
static int exact_color(uint32_t rgb)
{
    for (int i = 0; i < 16; i++)
        if (fb_palette[i] == rgb)
            return i;
    return -1;
}

// Nearest card color by squared RGB distance.
static uint8_t nearest_color(const int rgb[3])
{
    int best = 0;
    long best_distance = -1;
    for (int i = 0; i < 16; i++) {
        long distance = 0;
        for (int c = 0; c < 3; c++) {
            long d = rgb[c] - channel(fb_palette[i], c);
            distance += d * d;
        }
        if (best_distance < 0 || distance < best_distance) {
            best = i;
            best_distance = distance;
        }
    }
    return (uint8_t)best;
}

static int clamp255(int v)
{
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

// Decides the transparent color: the one asked for, or the color key shared
// by every pixel with alpha < 128.
static bool find_transparent(const uint8_t *rgba, size_t count, const convert_options *options,
                             convert_result *result, char *error, size_t error_size)
{
    result->transparent = FVB_NO_TRANSPARENCY;
    result->transparent_pixels = 0;
    const uint8_t *first = nullptr;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *p = rgba + 4 * i;
        if (!is_transparent(p))
            continue;
        result->transparent_pixels++;
        if (first == nullptr) {
            first = p;
        } else if (options->transparent == CONVERT_AUTO_TRANSPARENT && rgb_at(p) != rgb_at(first)) {
            snprintf(error, error_size,
                     "transparent pixels have different colors (#%06X and #%06X); "
                     "choose the transparent color with --transparent N",
                     (unsigned)rgb_at(first), (unsigned)rgb_at(p));
            return false;
        }
    }
    if (options->transparent != CONVERT_AUTO_TRANSPARENT) {
        result->transparent = options->transparent;
    } else if (first != nullptr) {
        int key = exact_color(rgb_at(first));
        if (key < 0) {
            snprintf(error, error_size,
                     "transparent pixels are #%06X, not a card color; "
                     "choose the transparent color with --transparent N",
                     (unsigned)rgb_at(first));
            return false;
        }
        result->transparent = key;
    }
    return true;
}

static bool map_exact(const uint8_t *rgba, int w, int h, uint8_t *indices,
                      char *error, size_t error_size)
{
    size_t misses = 0;
    int first_x = 0, first_y = 0;
    uint32_t first_rgb = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            size_t i = (size_t)y * (size_t)w + (size_t)x;
            if (is_transparent(rgba + 4 * i))
                continue;
            int color = exact_color(rgb_at(rgba + 4 * i));
            if (color >= 0) {
                indices[i] = (uint8_t)color;
            } else if (misses++ == 0) {
                first_x = x;
                first_y = y;
                first_rgb = rgb_at(rgba + 4 * i);
            }
        }
    if (misses > 0) {
        snprintf(error, error_size,
                 "%zu pixels are not card colors, the first at (%d, %d) is #%06X; "
                 "use the card palette (--write-palette) or --dither=fs / --dither=ordered",
                 misses, first_x, first_y, (unsigned)first_rgb);
        return false;
    }
    return true;
}

static bool map_floyd_steinberg(const uint8_t *rgba, int w, int h, uint8_t *indices,
                                char *error, size_t error_size)
{
    size_t count = (size_t)w * (size_t)h;
    int *work = malloc(count * 3 * sizeof *work);
    if (work == nullptr) {
        snprintf(error, error_size, "out of memory for a %dx%d image", w, h);
        return false;
    }
    for (size_t i = 0; i < count; i++)
        for (int c = 0; c < 3; c++)
            work[3 * i + (size_t)c] = rgba[4 * i + (size_t)c];

    // Neighbors that receive the error, in sixteenths.
    static const struct { int dx, dy, weight; } spread[] = {
        { 1, 0, 7 }, { -1, 1, 3 }, { 0, 1, 5 }, { 1, 1, 1 },
    };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            size_t i = (size_t)y * (size_t)w + (size_t)x;
            if (is_transparent(rgba + 4 * i))
                continue;
            int rgb[3];
            for (int c = 0; c < 3; c++)
                rgb[c] = clamp255(work[3 * i + (size_t)c]);
            uint8_t color = nearest_color(rgb);
            indices[i] = color;
            for (size_t s = 0; s < sizeof spread / sizeof spread[0]; s++) {
                int nx = x + spread[s].dx, ny = y + spread[s].dy;
                if (nx < 0 || nx >= w || ny >= h)
                    continue;
                size_t n = (size_t)ny * (size_t)w + (size_t)nx;
                for (int c = 0; c < 3; c++)
                    work[3 * n + (size_t)c] +=
                        (rgb[c] - channel(fb_palette[color], c)) * spread[s].weight / 16;
            }
        }
    free(work);
    return true;
}

// Ordered dithering works per channel on the DAC levels, then builds the
// index from the pin pattern (bit 3 red, bits 2..1 green, bit 0 blue). The
// levels are read from the palette's pure colors.
static int dac_level(int value, const int *levels, int level_count, int threshold)
{
    for (int l = 0; l + 1 < level_count; l++) {
        int low = levels[l], high = levels[l + 1];
        if (value <= high) {
            // Pick high when the position between the levels passes the threshold.
            return (value - low) * 16 > (threshold * 2 + 1) * (high - low) / 2 ? l + 1 : l;
        }
    }
    return level_count - 1;
}

static void map_ordered(const uint8_t *rgba, int w, int h, uint8_t *indices)
{
    static const int bayer[4][4] = {
        {  0,  8,  2, 10 },
        { 12,  4, 14,  6 },
        {  3, 11,  1,  9 },
        { 15,  7, 13,  5 },
    };
    const int red[2]   = { channel(fb_palette[0], 0), channel(fb_palette[8], 0) };
    const int green[4] = { channel(fb_palette[0], 1), channel(fb_palette[2], 1),
                           channel(fb_palette[4], 1), channel(fb_palette[6], 1) };
    const int blue[2]  = { channel(fb_palette[0], 2), channel(fb_palette[1], 2) };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            size_t i = (size_t)y * (size_t)w + (size_t)x;
            const uint8_t *p = rgba + 4 * i;
            if (is_transparent(p))
                continue;
            int exact = exact_color(rgb_at(p));   // keeps the tuned yellow and white
            if (exact >= 0) {
                indices[i] = (uint8_t)exact;
                continue;
            }
            int threshold = bayer[y % 4][x % 4];   // 0-15
            indices[i] = (uint8_t)(dac_level(p[0], red, 2, threshold) << 3
                                 | dac_level(p[1], green, 4, threshold) << 1
                                 | dac_level(p[2], blue, 2, threshold));
        }
}

bool convert_rgba(const uint8_t *rgba, int w, int h, const convert_options *options,
                  uint8_t *indices, convert_result *result, char *error, size_t error_size)
{
    size_t count = (size_t)w * (size_t)h;
    if (!find_transparent(rgba, count, options, result, error, error_size))
        return false;
    for (size_t i = 0; i < count; i++)
        if (is_transparent(rgba + 4 * i))
            indices[i] = (uint8_t)result->transparent;

    switch (options->dither) {
    case DITHER_NONE:
        return map_exact(rgba, w, h, indices, error, error_size);
    case DITHER_FLOYD_STEINBERG:
        return map_floyd_steinberg(rgba, w, h, indices, error, error_size);
    case DITHER_ORDERED:
        map_ordered(rgba, w, h, indices);
        return true;
    }
    snprintf(error, error_size, "unknown dither mode %d", (int)options->dither);
    return false;
}
