#include "utf8.h"

// Starts a sequence with a non-continuation byte; returns the code point for
// a single-byte character or UTF8_INVALID, or 0 with d->needed set.
static int start(Utf8Decoder *d, uint8_t byte, uint32_t *out)
{
    if (byte < 0x80) {
        *out = byte;
        return 1;
    }
    if (byte >= 0xC0 && byte < 0xE0) {
        *d = (Utf8Decoder){ .code_point = byte & 0x1Fu, .min = 0x80, .needed = 1 };
    } else if (byte >= 0xE0 && byte < 0xF0) {
        *d = (Utf8Decoder){ .code_point = byte & 0x0Fu, .min = 0x800, .needed = 2 };
    } else if (byte >= 0xF0 && byte < 0xF8) {
        *d = (Utf8Decoder){ .code_point = byte & 0x07u, .min = 0x10000, .needed = 3 };
    } else {
        *out = UTF8_INVALID;   // stray continuation byte or 0xF8-0xFF
        return 1;
    }
    return 0;
}

int utf8_feed(Utf8Decoder *d, uint8_t byte, uint32_t out[2])
{
    if (d->needed == 0)
        return start(d, byte, &out[0]);

    if ((byte & 0xC0) != 0x80) {
        // Cut short: report it, then start over with this byte.
        d->needed = 0;
        out[0] = UTF8_INVALID;
        return 1 + start(d, byte, &out[1]);
    }
    d->code_point = d->code_point << 6 | (byte & 0x3Fu);
    if (--d->needed > 0)
        return 0;
    uint32_t cp = d->code_point;
    bool valid = cp >= d->min && cp <= 0x10FFFF && (cp < 0xD800 || cp > 0xDFFF);
    out[0] = valid ? cp : UTF8_INVALID;
    return 1;
}

bool utf8_finish(Utf8Decoder *d, uint32_t *out)
{
    bool cut = d->needed > 0;
    *d = (Utf8Decoder){ 0 };
    if (cut)
        *out = UTF8_INVALID;
    return cut;
}
