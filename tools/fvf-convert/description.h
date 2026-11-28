// The font description file read by fvf-convert: plain text, one statement
// per line, words separated by spaces or tabs; lines starting with # are
// comments.
//
//   size 7x14              character width x height in pixels (1-255 each)
//   replacement ?          drawn for characters not in the font
//   range U+0020 U+007E    first and last character; repeat for more ranges
//
// A character is written directly (one UTF-8 character) or as U+ and 4-6
// hex digits. size, replacement and at least one range are required; ranges
// must not overlap and the replacement must be in one of them. The order of
// the ranges is the order of the characters in the sheet.
#pragma once

#include "fonts/fvf.h"

#include <stddef.h>
#include <stdint.h>

#define DESCRIPTION_MAX_RANGES 255

typedef struct {
    uint8_t   char_width, char_height;
    uint32_t  replacement;
    int       range_count;
    fvf_range ranges[DESCRIPTION_MAX_RANGES];
    uint32_t  char_count;    // sum of the range counts
} font_description;

// text: the whole file, NUL-terminated. On failure returns false and writes
// a one-line reason, starting with the line number, to error.
bool description_parse(const char *text, font_description *d, char *error, size_t error_size);
