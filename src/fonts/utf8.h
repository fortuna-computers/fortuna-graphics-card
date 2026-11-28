// Streaming UTF-8 decoder: bytes go in one at a time (text may arrive split
// across SPI chunks), code points come out.
//
// Malformed input (a stray continuation byte, a sequence cut short, an
// overlong form, a surrogate, a value beyond U+10FFFF, bytes 0xF8-0xFF)
// gives UTF8_INVALID once per bad sequence, which no font holds, so it draws
// as the replacement character.
#pragma once

#include <stdint.h>

enum : uint32_t { UTF8_INVALID = 0xFFFFFFFF };

typedef struct {
    uint32_t code_point;   // bits collected so far
    uint32_t min;          // smallest value this sequence may encode
    uint8_t needed;        // continuation bytes still expected
} Utf8Decoder;

// Feeds one byte; writes 0, 1 or 2 code points to out and returns how many
// (2 when a cut-short sequence is followed by a new start byte).
int utf8_feed(Utf8Decoder *d, uint8_t byte, uint32_t out[2]);

// End of the text: true, with *out = UTF8_INVALID, if a sequence was cut
// short. The decoder is ready for new text afterwards.
bool utf8_finish(Utf8Decoder *d, uint32_t *out);
