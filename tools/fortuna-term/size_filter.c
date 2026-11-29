#include "size_filter.h"

#include <string.h>

static const char PREFIX[] = "\033[8;";
enum { PREFIX_LEN = sizeof PREFIX - 1, MAX_DIGITS = 5 };

// Whether held + byte can still grow into a report: the prefix, digits,
// ';', digits, then 't' (checked by the caller).
static bool could_continue(const SizeFilter *f, uint8_t byte)
{
    size_t n = f->held_len;
    if (n < PREFIX_LEN)
        return byte == (uint8_t)PREFIX[n];
    int semicolons = 0;
    size_t digits = 0;   // in the current number
    for (size_t i = PREFIX_LEN; i < n; i++) {
        if (f->held[i] == ';') {
            semicolons++;
            digits = 0;
        } else {
            digits++;
        }
    }
    if (byte >= '0' && byte <= '9')
        return digits < MAX_DIGITS && n + 1 < SIZE_FILTER_HELD_MAX;
    if (byte == ';')
        return semicolons == 0 && digits > 0;
    return false;
}

// held + 't' is a whole report?
static bool completes(const SizeFilter *f, uint8_t byte)
{
    if (byte != 't' || f->held_len <= PREFIX_LEN)
        return false;
    // could_continue let in only digits and one ';' after a digit.
    return memchr(&f->held[PREFIX_LEN], ';', f->held_len - PREFIX_LEN) != nullptr
           && f->held[f->held_len - 1] != ';';
}

static void take_report(SizeFilter *f)
{
    int numbers[2] = { 0, 0 };
    int which = 0;
    for (size_t i = PREFIX_LEN; i < f->held_len; i++) {
        if (f->held[i] == ';')
            which++;
        else
            numbers[which] = numbers[which] * 10 + (f->held[i] - '0');
    }
    f->rows = numbers[0];
    f->cols = numbers[1];
    f->changed = true;
    f->held_len = 0;
}

size_t size_filter_flush(SizeFilter *f, uint8_t *out)
{
    size_t n = f->held_len;
    memcpy(out, f->held, n);
    f->held_len = 0;
    return n;
}

size_t size_filter_feed(SizeFilter *f, const uint8_t *in, size_t n, uint8_t *out)
{
    size_t len = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t byte = in[i];
        if (completes(f, byte)) {
            take_report(f);
            continue;
        }
        if (could_continue(f, byte)) {
            f->held[f->held_len++] = byte;
            continue;
        }
        // Not a report after all: what was held goes out, and this byte
        // may start a new one.
        len += size_filter_flush(f, &out[len]);
        if (byte == (uint8_t)PREFIX[0])
            f->held[f->held_len++] = byte;
        else
            out[len++] = byte;
    }
    return len;
}
