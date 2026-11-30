// Settings format: see config.h.
#include "config.h"

#include "config_storage.h"

#include <stdio.h>
#include <string.h>

enum {
    CONFIG_VERSION = 3,   // add 1 whenever fields are appended to the payload
    HEADER_SIZE = 8,      // magic, version, payload size
    CRC_SIZE = 4,
};

static const uint8_t magic[4] = { 'F', 'C', 'F', 'G' };

// What is in storage now, encoded: config_save compares against it.
static uint8_t stored[CONFIG_STORAGE_MAX];
static size_t stored_size;

// CRC-32 (IEEE 802.3, as zlib): bitwise, the blob is a few dozen bytes.
static uint32_t crc32(const uint8_t *data, size_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++)
            crc = crc & 1 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    }
    return ~crc;
}

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    put16(p, (uint16_t)v);
    put16(p + 2, (uint16_t)(v >> 16));
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static uint32_t get32(const uint8_t *p)
{
    return get16(p) | (uint32_t)get16(p + 2) << 16;
}

// ---- payload -------------------------------------------------------------------
//
// Version 1's fields, in order. Append new fields at the end of both
// functions (and bump CONFIG_VERSION); never move or remove one.

typedef struct {
    uint8_t *p;
    size_t n;
} Writer;

static void write8(Writer *w, uint8_t v)
{
    w->p[w->n++] = v;
}

static void write32(Writer *w, uint32_t v)
{
    put32(w->p + w->n, v);
    w->n += 4;
}

static size_t encode_payload(const TerminalSettings *s, uint8_t *p)
{
    Writer w = { p, 0 };
    write8(&w, s->font);
    write8(&w, (uint8_t)s->resolution);
    write32(&w, s->baud);
    write8(&w, (uint8_t)s->cursor);
    write8(&w, s->cursor_blink);
    write8(&w, (uint8_t)s->bold);
    write8(&w, (uint8_t)s->italic);
    write8(&w, (uint8_t)s->bell);
    write8(&w, s->fg);
    write8(&w, s->bg);
    write8(&w, s->gray);
    write8(&w, s->layout);
    write8(&w, s->inset_rows);   // version 2
    write8(&w, s->inset_cols);
    write8(&w, (uint8_t)s->aspect);   // version 3
    return w.n;
}

// Reads fields while the payload has bytes for them: a shorter (older)
// payload leaves the later fields as they were.
typedef struct {
    const uint8_t *p;
    size_t left;
} Reader;

static bool read8(Reader *r, uint8_t *v)
{
    if (r->left < 1)
        return false;
    *v = *r->p++;
    r->left--;
    return true;
}

static bool read32(Reader *r, uint32_t *v)
{
    if (r->left < 4)
        return false;
    *v = get32(r->p);
    r->p += 4;
    r->left -= 4;
    return true;
}

static void decode_payload(const uint8_t *p, size_t n, TerminalSettings *s)
{
    Reader r = { p, n };
    uint8_t v;
#define FIELD8(field, type)          \
    if (!read8(&r, &v))              \
        return;                      \
    s->field = (type)v;
    FIELD8(font, uint8_t)
    FIELD8(resolution, FbResolution)
    if (!read32(&r, &s->baud))
        return;
    FIELD8(cursor, TerminalCursor)
    FIELD8(cursor_blink, bool)
    FIELD8(bold, TerminalBold)
    FIELD8(italic, TerminalItalic)
    FIELD8(bell, TerminalBell)
    FIELD8(fg, uint8_t)
    FIELD8(bg, uint8_t)
    FIELD8(gray, uint8_t)
    FIELD8(layout, uint8_t)
    FIELD8(inset_rows, uint8_t)   // version 2
    FIELD8(inset_cols, uint8_t)
    FIELD8(aspect, OutputAspect)   // version 3
#undef FIELD8
}

// ---- blob ------------------------------------------------------------------------

static size_t encode(const TerminalSettings *s, uint8_t *blob)
{
    size_t n = encode_payload(s, blob + HEADER_SIZE);
    memcpy(blob, magic, sizeof magic);
    put16(blob + 4, CONFIG_VERSION);
    put16(blob + 6, (uint16_t)n);
    put32(blob + HEADER_SIZE + n, crc32(blob, HEADER_SIZE + n));
    return HEADER_SIZE + n + CRC_SIZE;
}

// Whether blob is a whole, undamaged settings blob; logs what is wrong.
static bool valid(const uint8_t *blob, size_t size)
{
    if (size < HEADER_SIZE + CRC_SIZE || memcmp(blob, magic, sizeof magic) != 0) {
        fprintf(stderr, "config: stored settings unreadable (%zu bytes, no header), defaults used\n",
                size);
        return false;
    }
    size_t n = get16(blob + 6);
    if (HEADER_SIZE + n + CRC_SIZE != size) {
        fprintf(stderr, "config: stored settings cut short (payload %zu, blob %zu bytes), "
                        "defaults used\n", n, size);
        return false;
    }
    if (get32(blob + HEADER_SIZE + n) != crc32(blob, HEADER_SIZE + n)) {
        fprintf(stderr, "config: stored settings fail the checksum, defaults used\n");
        return false;
    }
    return true;
}

bool config_load(TerminalSettings *out)
{
    uint8_t blob[CONFIG_STORAGE_MAX];
    size_t size = config_storage_read(blob, sizeof blob);
    bool ok = size > 0 && valid(blob, size);
    if (ok) {
        unsigned version = get16(blob + 4);
        if (version != CONFIG_VERSION)
            printf("config: settings version %u read by version %d firmware\n", version,
                   CONFIG_VERSION);
        decode_payload(blob + HEADER_SIZE, get16(blob + 6), out);
    } else if (size == 0) {
        printf("config: no stored settings, defaults used\n");
    }
    stored_size = encode(out, stored);   // what a save would write for these
    return ok;
}

bool config_save(const TerminalSettings *settings)
{
    uint8_t blob[CONFIG_STORAGE_MAX];
    size_t size = encode(settings, blob);
    if (size == stored_size && memcmp(blob, stored, size) == 0)
        return true;
    if (!config_storage_write(blob, size)) {
        fprintf(stderr, "config: settings not saved\n");
        return false;
    }
    memcpy(stored, blob, size);
    stored_size = size;
    printf("config: settings saved (%zu bytes)\n", size);
    return true;
}
