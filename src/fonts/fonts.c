#include "fonts.h"

#include "builtin.h"
#include "fvf.h"
#include "framebuffer/slot_memory.h"

#include <stdio.h>
#include <string.h>

enum { UPLOADED_SLOTS = FONT_SLOTS - FONT_BUILTIN_SLOTS };

static const Font *const builtin[FONT_BUILTIN_SLOTS] = {
    &font_fortuna, &font_toshiba, &font_vga, &font_ibm, &font_tiny5,
};

// An uploaded font: its ranges and glyphs live in two slot memory blocks,
// owned by these pointers (slot_memory.h); `font` points into them and is
// valid while `glyphs` is not null. Defragmentation moves the blocks, so
// fonts_get points `font` at them again before handing it out.
typedef struct {
    Font font;
    void *ranges;
    void *glyphs;
} Uploaded;

static Uploaded uploaded[UPLOADED_SLOTS];

const Font *fonts_get(uint16_t slot)
{
    if (slot < FONT_BUILTIN_SLOTS)
        return builtin[slot];
    if (slot >= FONT_SLOTS || uploaded[slot - FONT_BUILTIN_SLOTS].glyphs == nullptr)
        return nullptr;
    Uploaded *u = &uploaded[slot - FONT_BUILTIN_SLOTS];
    u->font.ranges = u->ranges;
    u->font.glyphs = u->glyphs;
    return &u->font;
}

static void free_uploaded(Uploaded *u)
{
    slot_free(&u->ranges);
    slot_free(&u->glyphs);
    u->font = (Font){ 0 };
}

// ---- Upload -----------------------------------------------------------------

typedef enum {
    UPLOAD_IDLE,
    UPLOAD_HEADER,   // collecting the FVF header
    UPLOAD_RANGES,   // collecting the range table
    UPLOAD_SHEET,    // slicing the character sheet into glyphs
    UPLOAD_DONE,     // every byte is in; only the end may come
    UPLOAD_DRAIN,    // rejected: the rest of the file is ignored
} UploadState;

static struct {
    UploadState state;
    uint16_t slot;
    uint32_t size;          // file size announced by the command
    uint8_t buf[FVF_HEADER_SIZE];   // the header, then one range at a time
    size_t buf_len;
    fvf_header header;
    int ranges_read;
    uint32_t chars;         // characters in the ranges read so far
    size_t sheet_stride;
    size_t sheet_size;
    size_t sheet_pos;       // sheet bytes sliced so far
} up;

static Uploaded *uploading(void)
{
    return &uploaded[up.slot - FONT_BUILTIN_SLOTS];
}

// Rejects the upload in progress: logs why, frees what it allocated and
// ignores the rest of its bytes.
static void upload_fail(const char *why)
{
    fprintf(stderr, "fonts: upload to slot %u rejected: %s\n", up.slot, why);
    if (up.state == UPLOAD_RANGES || up.state == UPLOAD_SHEET || up.state == UPLOAD_DONE)
        free_uploaded(uploading());
    up.state = UPLOAD_DRAIN;
}

void fonts_upload_begin(uint16_t slot, uint32_t size)
{
    if (up.state != UPLOAD_IDLE && up.state != UPLOAD_DRAIN)
        upload_fail("abandoned before its end");   // e.g. a resync
    up = (typeof(up)){ .state = UPLOAD_HEADER, .slot = slot, .size = size };
    const char *why = nullptr;
    if (slot < FONT_BUILTIN_SLOTS)
        why = "built-in font slot";
    else if (slot >= FONT_SLOTS)
        why = "no such slot";
    else if (uploading()->glyphs != nullptr)
        why = "slot in use (delete it first)";
    else if (size < FVF_HEADER_SIZE)
        why = "shorter than an FVF header";
    if (why != nullptr) {
        fprintf(stderr, "fonts: upload to slot %u rejected: %s (uploads go to slots %d-%d)\n",
                slot, why, FONT_BUILTIN_SLOTS, FONT_SLOTS - 1);
        up.state = UPLOAD_DRAIN;
    }
}

// The header is complete: check it and allocate the range table.
static void start_ranges(void)
{
    fvf_header *h = &up.header;
    if (!fvf_parse_header(up.buf, h)) {
        upload_fail("not an FVF file (bad magic, version, format, size or replacement)");
        return;
    }
    Uploaded *u = uploading();
    if (!slot_alloc(&u->ranges, (size_t)h->range_count * sizeof(FontRange))) {
        upload_fail("does not fit in memory");
        return;
    }
    up.buf_len = 0;
    up.state = UPLOAD_RANGES;
}

static void sort_ranges(FontRange *r, int n)
{
    for (int i = 1; i < n; i++) {
        FontRange key = r[i];
        int j = i - 1;
        for (; j >= 0 && r[j].first > key.first; j--)
            r[j + 1] = r[j];
        r[j + 1] = key;
    }
}

// The range table is complete: sort it, check it against the header and
// the file size, and allocate the glyphs.
static void start_sheet(void)
{
    Uploaded *u = uploading();
    FontRange *ranges = u->ranges;
    int n = up.header.range_count;
    sort_ranges(ranges, n);
    for (int i = 1; i < n; i++) {
        if (ranges[i].first - ranges[i - 1].first < ranges[i - 1].count) {
            char why[80];
            snprintf(why, sizeof why, "ranges at U+%04lX and U+%04lX overlap",
                     (unsigned long)ranges[i - 1].first, (unsigned long)ranges[i].first);
            upload_fail(why);
            return;
        }
    }

    u->font = (Font){
        .width = up.header.char_width,
        .height = up.header.char_height,
        .row_bytes = (uint8_t)((up.header.char_width + 7) / 8),
        .range_count = up.header.range_count,
        .glyph_count = (uint16_t)up.chars,
        .ranges = ranges,
    };
    // The replacement must be in the font: look it up by hand, since
    // font_glyph falls back to the replacement itself.
    bool found = false;
    for (int i = 0; i < n && !found; i++) {
        if (up.header.replacement - ranges[i].first < ranges[i].count) {
            u->font.replacement = (uint16_t)(ranges[i].glyph + (up.header.replacement - ranges[i].first));
            found = true;
        }
    }
    if (!found) {
        char why[64];
        snprintf(why, sizeof why, "replacement U+%04lX is not in any range",
                 (unsigned long)up.header.replacement);
        upload_fail(why);
        return;
    }

    up.sheet_stride = fvf_sheet_stride(&up.header);
    up.sheet_size = fvf_sheet_size(&up.header, up.chars);
    size_t expected = FVF_HEADER_SIZE + (size_t)n * FVF_RANGE_SIZE + up.sheet_size;
    if (up.size != expected) {
        char why[96];
        snprintf(why, sizeof why, "%lu characters of %ux%u need a %zu-byte file, it has %lu",
                 (unsigned long)up.chars, up.header.char_width, up.header.char_height, expected,
                 (unsigned long)up.size);
        upload_fail(why);
        return;
    }
    size_t glyph_bytes = (size_t)up.chars * font_glyph_size(&u->font);
    if (!slot_alloc(&u->glyphs, glyph_bytes)) {
        upload_fail("does not fit in memory");
        return;
    }
    memset(u->glyphs, 0, glyph_bytes);
    u->font.glyphs = u->glyphs;
    up.state = UPLOAD_SHEET;
}

static void add_range(void)
{
    fvf_range r;
    if (!fvf_parse_range(up.buf, &r)) {
        upload_fail("bad range (count 0 or beyond U+10FFFF)");
        return;
    }
    if (up.chars + r.count > UINT16_MAX) {
        upload_fail("more than 65535 characters");
        return;
    }
    FontRange *ranges = uploading()->ranges;
    ranges[up.ranges_read++] = (FontRange){ .first = r.first, .count = r.count,
                                            .glyph = (uint16_t)up.chars };
    up.chars += r.count;
    up.buf_len = 0;
    if (up.ranges_read == up.header.range_count)
        start_sheet();
}

// One byte of the sheet: its ink bits go into the glyphs of the cells they
// fall in. Bits past the last column (row padding) and cells after the last
// character are dropped.
static void slice_byte(uint8_t byte)
{
    const Font *f = &uploading()->font;
    size_t row = up.sheet_pos / up.sheet_stride;
    size_t first_bit = (up.sheet_pos % up.sheet_stride) * 8;
    uint32_t cell_row = (uint32_t)(row / f->height);
    int line = (int)(row % f->height);
    uint8_t *glyphs = uploading()->glyphs;
    for (int b = 0; b < 8; b++) {
        if (!(byte & (0x80 >> b)))
            continue;
        size_t px = first_bit + (size_t)b;
        size_t column = px / f->width;
        if (column >= up.header.columns)
            break;
        uint32_t g = cell_row * up.header.columns + (uint32_t)column;
        if (g >= up.chars)
            break;
        int x = (int)(px % f->width);
        glyphs[g * font_glyph_size(f) + (size_t)line * f->row_bytes + (size_t)x / 8] |=
            (uint8_t)(0x80 >> (x % 8));
    }
    if (++up.sheet_pos == up.sheet_size)
        up.state = UPLOAD_DONE;
}

static size_t collect(const uint8_t **data, size_t *n, size_t want)
{
    size_t take = want - up.buf_len < *n ? want - up.buf_len : *n;
    memcpy(&up.buf[up.buf_len], *data, take);
    up.buf_len += take;
    *data += take;
    *n -= take;
    return up.buf_len;
}

void fonts_upload_data(const uint8_t *data, size_t n)
{
    while (n > 0) {
        switch (up.state) {
        case UPLOAD_IDLE:
            fprintf(stderr, "fonts: %zu upload bytes with no upload in progress (bug)\n", n);
            return;
        case UPLOAD_DRAIN:
            return;
        case UPLOAD_HEADER:
            if (collect(&data, &n, FVF_HEADER_SIZE) == FVF_HEADER_SIZE)
                start_ranges();
            break;
        case UPLOAD_RANGES:
            if (collect(&data, &n, FVF_RANGE_SIZE) == FVF_RANGE_SIZE)
                add_range();
            break;
        case UPLOAD_SHEET:
            slice_byte(*data++);
            n--;
            break;
        case UPLOAD_DONE:
            upload_fail("data goes on after the sheet");   // the size check rules it out
            return;
        }
    }
}

void fonts_upload_end(void)
{
    switch (up.state) {
    case UPLOAD_DONE: {
        const Font *f = &uploading()->font;
        printf("fonts: slot %u: %ux%u, %u characters in %u ranges\n", up.slot, f->width,
               f->height, f->glyph_count, f->range_count);
        break;
    }
    case UPLOAD_HEADER:
    case UPLOAD_RANGES:
    case UPLOAD_SHEET:
        upload_fail("file ends early");
        break;
    case UPLOAD_DRAIN:
    case UPLOAD_IDLE:
        break;
    }
    up.state = UPLOAD_IDLE;
}

// ---- Slots ------------------------------------------------------------------

void fonts_delete(uint16_t slot)
{
    if (slot < FONT_BUILTIN_SLOTS || slot >= FONT_SLOTS) {
        fprintf(stderr, "fonts: delete of slot %u ignored: uploaded fonts are in slots %d-%d\n",
                slot, FONT_BUILTIN_SLOTS, FONT_SLOTS - 1);
        return;
    }
    free_uploaded(&uploaded[slot - FONT_BUILTIN_SLOTS]);
}

void fonts_delete_all(void)
{
    if (up.state != UPLOAD_IDLE && up.state != UPLOAD_DRAIN)
        upload_fail("abandoned by a mode switch");
    up.state = UPLOAD_IDLE;
    for (int i = 0; i < UPLOADED_SLOTS; i++)
        free_uploaded(&uploaded[i]);
}
