#include "sheet.h"

#include <stdio.h>
#include <stdlib.h>

static bool is_ink(const uint8_t *rgba, int w, int x, int y)
{
    return rgba[((size_t)y * w + x) * 4 + 3] >= 128;
}

bool sheet_pack(const uint8_t *rgba, int w, int h, const font_description *d,
                uint8_t **bits, size_t *size, sheet_result *result,
                char *error, size_t error_size)
{
    int cw = d->char_width, ch = d->char_height;
    if (w % cw != 0 || h % ch != 0) {
        snprintf(error, error_size, "%dx%d sheet is not a whole number of %dx%d characters",
                 w, h, cw, ch);
        return false;
    }
    if (w / cw > UINT16_MAX) {
        snprintf(error, error_size, "%d characters per row, more than %d", w / cw, UINT16_MAX);
        return false;
    }
    fvf_header header = { .char_width = (uint8_t)cw, .char_height = (uint8_t)ch,
                          .columns = (uint16_t)(w / cw) };
    uint32_t rows = (d->char_count + header.columns - 1) / header.columns;
    if (rows > (uint32_t)(h / ch)) {
        snprintf(error, error_size, "%u characters need %u rows of %u, the sheet has %d",
                 (unsigned)d->char_count, (unsigned)rows, (unsigned)header.columns, h / ch);
        return false;
    }

    size_t transparent = 0;
    for (size_t i = 0; i < (size_t)w * h; i++)
        transparent += rgba[i * 4 + 3] < 128;
    if (transparent == 0) {
        snprintf(error, error_size, "no transparent pixels: every pixel would be ink "
                                    "(the background must be transparent)");
        return false;
    }

    size_t stride = fvf_sheet_stride(&header);
    *size = fvf_sheet_size(&header, d->char_count);
    *bits = calloc(*size, 1);
    if (*bits == nullptr) {
        snprintf(error, error_size, "out of memory (%zu bytes)", *size);
        return false;
    }

    *result = (sheet_result){ .columns = header.columns };
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            if (!is_ink(rgba, w, x, y))
                continue;
            uint32_t cell = (uint32_t)(y / ch) * header.columns + (uint32_t)(x / cw);
            if (cell >= d->char_count)
                result->dropped_ink++;
            else
                (*bits)[(size_t)y * stride + x / 8] |= (uint8_t)(0x80 >> (x % 8));
        }
    }
    return true;
}
