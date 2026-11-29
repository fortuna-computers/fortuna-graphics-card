// FVF (Fortuna VGA Font): the card's font format, see doc/modules/fonts.md.
// Shared by the PC font converter (writing) and the card's fonts module
// (parsing; fonts.c slices the sheet while it streams in).
//
// File layout: header, range table (range_count entries), then the character
// sheet: 1 bit per pixel, leftmost pixel in bit 7, each pixel row of the sheet
// starting on a new byte. Characters sit side by side, `columns` per sheet
// row, in range order; cells after the last character are 0.
#pragma once

#include <stddef.h>
#include <stdint.h>

#define FVF_HEADER_SIZE 13
#define FVF_RANGE_SIZE 6
#define FVF_VERSION 1
#define FVF_MAX_CODE_POINT 0x10FFFF

enum { FVF_UNCOMPRESSED = 0 };

typedef struct {
    uint8_t  version;
    uint8_t  format;          // FVF_UNCOMPRESSED
    uint8_t  char_width, char_height;
    uint16_t columns;         // characters per sheet row
    uint8_t  range_count;
    uint32_t replacement;     // code point drawn for characters not in the font
} fvf_header;

typedef struct {
    uint32_t first;           // first code point
    uint16_t count;           // number of characters
} fvf_range;

// Magic "FF", then the fields little endian.
void fvf_write_header(const fvf_header *h, uint8_t out[FVF_HEADER_SIZE]);

// False on a bad magic, an unknown version or format, a zero width, height,
// column or range count, or a replacement beyond U+10FFFF; h is then left
// unspecified.
bool fvf_parse_header(const uint8_t in[FVF_HEADER_SIZE], fvf_header *h);

void fvf_write_range(const fvf_range *r, uint8_t out[FVF_RANGE_SIZE]);

// False on a zero count or a range reaching beyond U+10FFFF.
bool fvf_parse_range(const uint8_t in[FVF_RANGE_SIZE], fvf_range *r);

// Bytes in one pixel row of the sheet, and in the whole sheet for
// char_count characters.
size_t fvf_sheet_stride(const fvf_header *h);
size_t fvf_sheet_size(const fvf_header *h, uint32_t char_count);
