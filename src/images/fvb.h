// FVB (Fortuna VGA Bitmap): the card's only image format, see
// doc/modules/images.md. Shared by the PC image converter (encoding; decoding
// for --to-png), the card's images module (header parsing) and screenshots.
//
// Pixels handed to the encoders are palette indices 0-15, one per byte,
// row by row with no padding (width * height bytes).
#pragma once

#include <stddef.h>
#include <stdint.h>

#define FVB_HEADER_SIZE 9
#define FVB_VERSION 1
#define FVB_NO_TRANSPARENCY 255

enum { FVB_RAW = 0, FVB_RLE = 1 };

typedef struct {
    uint8_t  version;
    uint16_t width, height;
    uint8_t  transparent;   // 0-15, or FVB_NO_TRANSPARENCY
    uint8_t  format;        // FVB_RAW or FVB_RLE
} fvb_header;

// Magic "FB", then the fields little endian.
void fvb_write_header(const fvb_header *h, uint8_t out[FVB_HEADER_SIZE]);

// False on a bad magic, an unknown version or format, or a transparent value
// that is neither 0-15 nor 255; h is then left unspecified.
bool fvb_parse_header(const uint8_t in[FVB_HEADER_SIZE], fvb_header *h);

// Format 0: two pixels per byte, first pixel in the high nibble; an odd width
// leaves a zero low nibble at the end of each row.
size_t fvb_raw_size(uint16_t w, uint16_t h);
void   fvb_pack_raw(const uint8_t *pixels, uint16_t w, uint16_t h, uint8_t *out);

// Format 1: one byte per run, high nibble = length - 1 (1-16 pixels), low
// nibble = color; runs never cross a row. out must hold w * h bytes (the worst
// case); returns the bytes written.
size_t fvb_encode_rle(const uint8_t *pixels, uint16_t w, uint16_t h, uint8_t *out);

// Decodes the data after the header (size bytes) into pixels, w * h bytes.
// False when the data doesn't match the header: a wrong size, a run that
// crosses a row, too few or too many runs.
bool fvb_decode(const fvb_header *h, const uint8_t *data, size_t size, uint8_t *pixels);
