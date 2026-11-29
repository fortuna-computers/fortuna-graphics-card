// Takes the card's size reports (ESC [ 8 ; rows ; cols t, terminal.md §
// Resize) out of the byte stream from the card, so the shell never sees
// them; the rest passes through unchanged. A report may arrive split
// across reads: bytes that could still start one are held back until the
// next byte decides, or until size_filter_flush (the caller flushes when
// the line goes quiet, so a lone Esc typed on the card isn't held).
#pragma once

#include <stddef.h>
#include <stdint.h>

enum { SIZE_FILTER_HELD_MAX = 16 };   // "\033[8;" + two numbers of up to 5 digits + "t"

typedef struct {
    uint8_t held[SIZE_FILTER_HELD_MAX];
    size_t held_len;
    int rows, cols;   // the last report found (0 = none yet)
    bool changed;     // a report was found since the caller last cleared it
} SizeFilter;

// out needs room for n + SIZE_FILTER_HELD_MAX bytes. Returns how many bytes
// were written to out.
size_t size_filter_feed(SizeFilter *f, const uint8_t *in, size_t n, uint8_t *out);

// Writes out the bytes held back (out: SIZE_FILTER_HELD_MAX bytes); returns
// how many.
size_t size_filter_flush(SizeFilter *f, uint8_t *out);
