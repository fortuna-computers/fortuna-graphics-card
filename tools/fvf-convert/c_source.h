// fvf-convert --c NAME: writes a font as C source for the firmware's
// built-in fonts (src/fonts/builtin/), already sliced into the in-memory
// format of src/fonts/font.h: `const Font font_NAME`, ranges sorted by first
// code point, one glyph per line.
#pragma once

#include "description.h"

#include <stdint.h>
#include <stdio.h>

// bits: the packed sheet (sheet_pack) with `columns` characters per row.
// source: what to name as the origin in the header comment. False on a write
// error.
bool c_source_write(FILE *out, const char *name, const char *source, const font_description *d,
                    uint16_t columns, const uint8_t *bits);
