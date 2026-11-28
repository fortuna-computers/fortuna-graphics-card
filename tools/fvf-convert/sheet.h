// Turns an RGBA character sheet into FVF bits: the policy part of
// fvf-convert (no file I/O, so tests drive it directly).
//
// Opaque pixels (alpha >= 128) are ink, transparent ones are background.
// A sheet with no transparent pixels is read by brightness instead: light
// pixels (luma >= 128) are ink, dark ones background.
// The image width must be a multiple of the character width (it sets the
// characters per sheet row) and its height a multiple of the character
// height, with enough rows for every character. Cells after the last
// character are dropped (bits 0).
#pragma once

#include "description.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint16_t columns;          // characters per sheet row
    size_t   dropped_ink;      // ink pixels in cells after the last character
    bool     ink_from_brightness;   // the sheet was fully opaque
} sheet_result;

// rgba: w * h pixels of R, G, B, A. On success *bits is malloc'ed and holds
// *size bytes (fvf_sheet_size); on failure returns false and writes a
// one-line reason to error.
bool sheet_pack(const uint8_t *rgba, int w, int h, const font_description *d,
                uint8_t **bits, size_t *size, sheet_result *result,
                char *error, size_t error_size);
