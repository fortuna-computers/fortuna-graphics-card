// Turns RGBA pixels into card palette indices for an FVB image: the policy
// part of fvb-convert (no file I/O, so tests drive it directly).
#pragma once

#include <stddef.h>
#include <stdint.h>

typedef enum {
    DITHER_NONE,             // every opaque pixel must be a card color exactly
    DITHER_FLOYD_STEINBERG,
    DITHER_ORDERED,          // 4x4 Bayer
} dither_mode;

enum { CONVERT_AUTO_TRANSPARENT = -1 };

typedef struct {
    dither_mode dither;
    // Pixels with alpha < 128 become this color index. CONVERT_AUTO_TRANSPARENT:
    // take it from the image (color key), i.e. all such pixels must share one
    // RGB that is a card color; with no such pixels there is no transparency.
    int transparent;
} convert_options;

typedef struct {
    int    transparent;          // 0-15, or FVB_NO_TRANSPARENCY
    size_t transparent_pixels;   // pixels with alpha < 128
} convert_result;

// rgba: w * h pixels of R, G, B, A. indices: w * h bytes out.
// On failure returns false and writes a one-line reason to error.
bool convert_rgba(const uint8_t *rgba, int w, int h, const convert_options *options,
                  uint8_t *indices, convert_result *result, char *error, size_t error_size);
