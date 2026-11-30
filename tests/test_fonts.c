// Fonts (task 7) and the FPS overlay (task 6.7) end to end: the UTF-8
// decoder, glyph lookup with the replacement character, character drawing
// (colors, transparent background, clipping), FVF upload into font slots
// (streamed, split, larger than the receive queue, rejected files keeping the
// stream in sync), delete, the mode switch, the text command 0x28, the
// built-in fonts against their sheets in data/fonts/, and the FPS counter.
#include "check.h"
#include "reference.h"
#include "row_text.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "description.h"
#include "fonts/builtin.h"
#include "fonts/fonts.h"
#include "fonts/fvf.h"
#include "fonts/utf8.h"
#include "fortuna_client.h"
#include "framebuffer/fps.h"
#include "framebuffer/framebuffer.h"
#include "output/output.h"
#include "sheet.h"
#include "stb_image.h"

#include <stdlib.h>
#include <string.h>

static Framebuffer card;   // drawn by the commands (640x480)

static void send(const uint8_t *bytes, int len)
{
    CHECK(len > 0);
    for (int sent = 0; sent < len; sent += 1000) {
        int n = len - sent < 1000 ? len - sent : 1000;
        comm_test_transfer(bytes + sent, nullptr, (size_t)n);
    }
}

static void reset(void)
{
    CHECK(comm_init(&card));   // also empties the uploaded font slots
    fb_clear(&card, 0);
}

static bool still_in_sync(void)
{
    uint8_t b[8];
    send(b, fc_pixel(b, sizeof b, 0, 0, 15));
    bool ok = fb_get_pixel(&card, 0, 0) == 15;
    fb_set_pixel(&card, 0, 0, 0);
    return ok;
}

static bool blank(const Framebuffer *fb)
{
    for (int i = 0; i < fb->stride * fb->height; i++)
        if (fb->pixels[i] != 0)
            return false;
    return true;
}

static void text(int16_t x, int16_t y, uint16_t slot, uint8_t fg, uint8_t bg, const char *s,
                 size_t len)
{
    size_t max = 11 + len;
    uint8_t *b = malloc(max);
    send(b, fc_text(b, max, x, y, slot, fg, bg, s, (uint16_t)len));
    free(b);
}

// ---- UTF-8 -------------------------------------------------------------------

// Decodes a whole string; returns the number of code points written to out.
static int decode(const char *s, size_t len, uint32_t *out)
{
    Utf8Decoder d = { 0 };
    int n = 0;
    for (size_t i = 0; i < len; i++)
        n += utf8_feed(&d, (uint8_t)s[i], &out[n]);
    if (utf8_finish(&d, &out[n]))
        n++;
    return n;
}

static bool decodes_to(const char *s, size_t len, const uint32_t *want, int want_n)
{
    uint32_t out[16];
    int n = decode(s, len, out);
    if (n != want_n || memcmp(out, want, sizeof out[0] * (size_t)n) != 0) {
        fprintf(stderr, "  decoded %d code points:", n);
        for (int i = 0; i < n; i++)
            fprintf(stderr, " %lX", (unsigned long)out[i]);
        fprintf(stderr, "\n");
        return false;
    }
    return true;
}

#define DECODES(s, ...) \
    decodes_to(s, sizeof(s) - 1, (const uint32_t[]){ __VA_ARGS__ }, \
               (int)(sizeof((const uint32_t[]){ __VA_ARGS__ }) / sizeof(uint32_t)))

static void test_utf8(void)
{
    const uint32_t X = UTF8_INVALID;
    CHECK(DECODES("Az~", 'A', 'z', '~'));
    CHECK(DECODES("\xC3\xA3\xC3\x95", 0xE3, 0xD5));                 // ã Õ
    CHECK(DECODES("\xE2\x94\x80", 0x2500));                          // ─
    CHECK(DECODES("\xF0\x9F\x98\x80", 0x1F600));                     // 4 bytes
    CHECK(DECODES("\xF4\x8F\xBF\xBF", 0x10FFFF));                    // the last one
    CHECK(DECODES("\x80" "A", X, 'A'));                              // stray continuation
    CHECK(DECODES("\xC3" "A", X, 'A'));                              // cut short
    CHECK(DECODES("\xE2\x94" "\xC3\xA3", X, 0xE3));                  // cut by a new start
    CHECK(DECODES("A\xE2\x94", 'A', X));                             // cut by the end
    CHECK(DECODES("\xC0\x80", X));                                   // overlong NUL
    CHECK(DECODES("\xE0\x80\x80", X));                               // overlong
    CHECK(DECODES("\xED\xA0\x80", X));                               // surrogate
    CHECK(DECODES("\xF4\x90\x80\x80", X));                           // beyond U+10FFFF
    CHECK(DECODES("\xF8" "\xFF" "A", X, X, 'A'));
}

// ---- A small test font -------------------------------------------------------
//
// 3x4 characters, two ranges given out of order in the FVF ('a'-'b' first,
// then 'A'-'C'), replacement 'C'. Each glyph is a distinct pattern.

enum { TW = 3, TH = 4, TCHARS = 5 };
static const char *const test_glyphs[TCHARS][TH] = {
    { "#..", ".#.", "..#", "###" },   // a
    { "###", "#.#", "#.#", "#.." },   // b
    { ".#.", "#.#", "###", "#.#" },   // A
    { "##.", "#.#", "##.", "#.#" },   // B
    { ".##", "#..", "#..", ".##" },   // C (replacement)
};
static const uint32_t test_code_points[TCHARS] = { 'a', 'b', 'A', 'B', 'C' };

// Builds an FVF file with `columns` characters per sheet row; returns its
// size.
static size_t make_test_fvf(uint8_t *out, uint16_t columns)
{
    fvf_header h = { .version = FVF_VERSION, .format = FVF_UNCOMPRESSED, .char_width = TW,
                     .char_height = TH, .columns = columns, .range_count = 2,
                     .replacement = 'C' };
    fvf_write_header(&h, out);
    fvf_write_range(&(fvf_range){ 'a', 2 }, out + FVF_HEADER_SIZE);
    fvf_write_range(&(fvf_range){ 'A', 3 }, out + FVF_HEADER_SIZE + FVF_RANGE_SIZE);
    uint8_t *sheet = out + FVF_HEADER_SIZE + 2 * FVF_RANGE_SIZE;
    size_t size = fvf_sheet_size(&h, TCHARS), stride = fvf_sheet_stride(&h);
    memset(sheet, 0, size);
    for (int g = 0; g < TCHARS; g++)
        for (int v = 0; v < TH; v++)
            for (int u = 0; u < TW; u++)
                if (test_glyphs[g][v][u] == '#') {
                    size_t row = (size_t)(g / columns) * TH + (size_t)v;
                    size_t px = (size_t)(g % columns) * TW + (size_t)u;
                    sheet[row * stride + px / 8] |= (uint8_t)(0x80 >> (px % 8));
                }
    return FVF_HEADER_SIZE + 2 * FVF_RANGE_SIZE + size;
}

static void upload(uint16_t slot, const uint8_t *fvf, size_t size)
{
    size_t max = 7 + size;
    uint8_t *b = malloc(max);
    send(b, fc_upload_font(b, max, slot, fvf, (uint32_t)size));
    free(b);
}

static void upload_test_font(uint16_t slot)
{
    uint8_t fvf[256];
    upload(slot, fvf, make_test_fvf(fvf, 4));
}

// Glyph g of the test font, drawn at (x, y) of the card's framebuffer?
static bool test_glyph_at(int g, int x, int y, uint8_t fg, int bg)
{
    for (int v = 0; v < TH; v++)
        for (int u = 0; u < TW; u++) {
            bool ink = test_glyphs[g][v][u] == '#';
            int want = ink ? fg : bg;
            if (want >= 0 && fb_get_pixel(&card, (int16_t)(x + u), (int16_t)(y + v)) != want)
                return false;
        }
    return true;
}

static void test_lookup_and_slicing(void)
{
    reset();
    // Sheets with 1, 2 and 5 characters per row slice the same.
    for (uint16_t columns = 1; columns <= TCHARS; columns++) {
        CHECK(fonts_get(8) == nullptr);
        uint8_t fvf[256];
        upload(8, fvf, make_test_fvf(fvf, columns));
        const Font *f = fonts_get(8);
        CHECK(f != nullptr);
        if (f == nullptr)
            return;
        CHECK(f->width == TW && f->height == TH && f->row_bytes == 1 && f->glyph_count == TCHARS);
        CHECK(f->range_count == 2 && f->ranges[0].first == 'A' && f->ranges[1].first == 'a');
        for (int g = 0; g < TCHARS; g++) {
            const uint8_t *glyph = font_glyph(f, test_code_points[g]);
            bool ok = true;
            for (int v = 0; v < TH; v++)
                for (int u = 0; u < TW; u++)
                    ok &= ((glyph[v] >> (7 - u)) & 1) == (test_glyphs[g][v][u] == '#');
            CHECK(ok);
        }
        // Missing characters, the gap between ranges and invalid UTF-8 give C.
        const uint8_t *c = font_glyph(f, 'C');
        CHECK(font_glyph(f, 'D') == c && font_glyph(f, '`') == c && font_glyph(f, 0) == c);
        CHECK(font_glyph(f, 'c') == c && font_glyph(f, UTF8_INVALID) == c);
        uint8_t b[4];
        send(b, fc_delete_font(b, sizeof b, 8));
    }
}

// ---- Drawing -----------------------------------------------------------------

static void test_draw_char(void)
{
    reset();
    upload_test_font(8);
    const Font *f = fonts_get(8);
    font_draw_char(&card, 10, 10, f, 'a', 14, 1);
    CHECK(test_glyph_at(0, 10, 10, 14, 1));

    // Transparent background leaves what was there.
    fb_fill_rect(&card, 20, 10, TW, TH, 5);
    font_draw_char(&card, 20, 10, f, 'B', 14, FONT_TRANSPARENT);
    CHECK(test_glyph_at(3, 20, 10, 14, 5));

    // Clipped at every edge; far off-screen draws nothing.
    fb_clear(&card, 0);
    font_draw_char(&card, -1, -2, f, 'A', 15, 2);
    // Rows 2-3 of 'A' ("###", "#.#"), columns 1-2, land at (0..1, 0..1).
    CHECK(strncmp(row_text(&card, 0), "ff0", 3) == 0);
    CHECK(strncmp(row_text(&card, 1), "2f0", 3) == 0);
    font_draw_char(&card, 638, 478, f, 'A', 15, 2);
    CHECK(fb_get_pixel(&card, 638, 478) == 2 && fb_get_pixel(&card, 639, 478) == 15);
    font_draw_char(&card, INT16_MIN, 0, f, 'A', 15, 2);
    font_draw_char(&card, INT16_MAX, INT16_MAX, f, 'A', 15, 2);
    CHECK(fb_get_pixel(&card, 0, 2) == 0);

    // A glyph wider than 8 pixels spans two bytes per row.
    static const uint8_t wide_glyphs[2] = { 0xFF, 0xC0 };   // 10 pixels of ink, 1 row
    static const FontRange wide_range = { 'x', 1, 0 };
    Font wide = { .width = 10, .height = 1, .row_bytes = 2, .range_count = 1, .glyph_count = 1,
                  .ranges = &wide_range, .glyphs = wide_glyphs };
    fb_clear(&card, 0);
    font_draw_char(&card, 1, 5, &wide, 'x', 9, 0);
    CHECK(strncmp(row_text(&card, 5), "099999999990", 12) == 0);

    // font_draw_text: advances by the width, returns the next x.
    fb_clear(&card, 0);
    CHECK(font_draw_text(&card, 0, 0, f, 7, FONT_TRANSPARENT, "aB\xC3", 3) == 3 * TW);
    CHECK(test_glyph_at(0, 0, 0, 7, -1) && test_glyph_at(3, TW, 0, 7, -1)
          && test_glyph_at(4, 2 * TW, 0, 7, -1));
}

static void test_text_command(void)
{
    reset();
    upload_test_font(9);
    text(5, 7, 9, 12, 3, "Ab", 2);
    CHECK(test_glyph_at(2, 5, 7, 12, 3) && test_glyph_at(1, 5 + TW, 7, 12, 3));

    // bg 255 is transparent; another bg above 15 is masked to a color.
    fb_clear(&card, 0);
    text(0, 0, 9, 4, FC_TRANSPARENT, "a", 1);
    CHECK(test_glyph_at(0, 0, 0, 4, 0));
    fb_clear(&card, 6);
    text(0, 0, 9, 4, FC_TRANSPARENT, "a", 1);
    CHECK(test_glyph_at(0, 0, 0, 4, 6));
    text(0, 0, 9, 4, 0x13, "a", 1);
    CHECK(test_glyph_at(0, 0, 0, 4, 3));

    // Unknown characters and malformed UTF-8 draw the replacement 'C'.
    fb_clear(&card, 0);
    text(0, 0, 9, 1, 0, "z\xFF\xC3\xA3", 4);
    for (int i = 0; i < 3; i++)
        CHECK(test_glyph_at(4, i * TW, 0, 1, 0));

    // A multi-byte character split across transfers.
    fb_clear(&card, 0);
    uint8_t b[32];
    int n = fc_text(b, sizeof b, 0, 0, FC_FONT_FORTUNA, 15, 0, "\xC3\xA3", 2);
    for (int i = 0; i < n; i++)
        comm_test_transfer(&b[i], nullptr, 1);
    Framebuffer want = {};
    CHECK(fb_init(&want, 640, 480));
    font_draw_char(&want, 0, 0, &font_fortuna, 0xE3, 15, 0);
    CHECK(memcmp(want.pixels, card.pixels, (size_t)card.stride * 480) == 0);

    // Empty text, empty slot and a missing slot draw nothing, in sync.
    fb_clear(&card, 0);
    text(0, 0, 9, 15, 15, "", 0);
    text(0, 0, 10, 15, 15, "abc", 3);
    text(0, 0, 999, 15, 15, "abc", 3);
    CHECK(blank(&card) && still_in_sync());

    // 20000 characters (more than the receive queue): runs off the right
    // edge, past the int16 range, and the stream stays in sync.
    size_t len = 20000;
    char *s = malloc(len);
    memset(s, 'A', len);
    text(-6, 0, 9, 15, 1, s, len);
    free(s);
    CHECK(test_glyph_at(2, 0, 0, 15, 1) && test_glyph_at(2, 636, 0, 15, 1));
    CHECK(still_in_sync());

    // Negative start: only the visible part is drawn.
    fb_clear(&card, 0);
    text(INT16_MIN, 10, 9, 15, 1, "abc", 3);
    text(-TW, 10, 9, 15, 1, "aA", 2);
    CHECK(test_glyph_at(2, 0, 10, 15, 1));
    fb_free(&want);
}

// ---- Slots and upload --------------------------------------------------------

static uint32_t available_memory(void)
{
    uint8_t b[1];
    send(b, fc_info(b, sizeof b));
    uint8_t tx[FC_EVENT_MAX_SIZE], rx[FC_EVENT_MAX_SIZE];
    memset(tx, 0xFF, sizeof tx);
    comm_test_transfer(tx, rx, sizeof tx);
    FcParser p;
    fc_parser_init(&p);
    FcEvent e = { 0 };
    for (size_t i = 0; i < sizeof rx; i++)
        if (fc_parser_feed(&p, rx[i], &e))
            break;
    CHECK(e.type == FC_EV_INFO);
    return e.info.available_memory;
}

// 0xF4 moves an uploaded font's blocks: text still draws with it.
static void test_defragment_moves_font(void)
{
    reset();
    uint8_t filler[9 + 32 * 32 / 2] = { 'F', 'B', 1, 32, 0, 32, 0, 255, 0 };
    size_t max = 7 + sizeof filler;
    uint8_t *b = malloc(max);
    send(b, fc_upload_image(b, max, 0, filler, sizeof filler));   // a block before the font
    free(b);
    upload_test_font(9);
    const uint8_t *before = fonts_get(9)->glyphs;
    uint8_t c[4];
    send(c, fc_delete_image(c, sizeof c, 0));
    send(c, fc_defragment(c, sizeof c));
    comm_poll();   // the defragment runs on the card's next pass, busy up meanwhile
    const Font *f = fonts_get(9);
    CHECK(f != nullptr && f->glyphs != before);   // it moved
    text(5, 7, 9, 12, 3, "Ab", 2);
    CHECK(test_glyph_at(2, 5, 7, 12, 3) && test_glyph_at(1, 5 + TW, 7, 12, 3));
}

static void test_split_upload(void)
{
    reset();
    uint8_t fvf[256], b[300];
    int n = fc_upload_font(b, sizeof b, 8, fvf, (uint32_t)make_test_fvf(fvf, 2));
    for (int i = 0; i < n; i++)
        comm_test_transfer(&b[i], nullptr, 1);
    text(0, 0, 8, 15, 0, "b", 1);
    CHECK(test_glyph_at(1, 0, 0, 15, 0));
}

// A 16x16 font of 2000 characters (64 KB): far beyond the receive queue.
static void test_large_upload(void)
{
    reset();
    uint32_t before = available_memory();
    enum { W = 16, H = 16, N = 2000, COLUMNS = 40 };
    fvf_header h = { .version = FVF_VERSION, .format = FVF_UNCOMPRESSED, .char_width = W,
                     .char_height = H, .columns = COLUMNS, .range_count = 1,
                     .replacement = 0x4E00 };
    size_t sheet = fvf_sheet_size(&h, N), size = FVF_HEADER_SIZE + FVF_RANGE_SIZE + sheet;
    uint8_t *fvf = calloc(size, 1);
    fvf_write_header(&h, fvf);
    fvf_write_range(&(fvf_range){ 0x4E00, N }, fvf + FVF_HEADER_SIZE);
    // Character i has one pixel at (i % 16, i / 16 % 16).
    size_t stride = fvf_sheet_stride(&h);
    for (int i = 0; i < N; i++) {
        size_t row = (size_t)(i / COLUMNS) * H + (size_t)(i / W % H);
        size_t px = (size_t)(i % COLUMNS) * W + (size_t)(i % W);
        fvf[FVF_HEADER_SIZE + FVF_RANGE_SIZE + row * stride + px / 8] |= (uint8_t)(0x80 >> (px % 8));
    }
    upload(15, fvf, size);
    free(fvf);
    CHECK(fonts_get(15) != nullptr);
    CHECK(before - available_memory() >= (uint32_t)N * W / 8 * H);

    bool ok = true;
    for (int i = 0; i < N; i += 37) {
        fb_clear(&card, 0);
        char s[4] = { (char)(0xE0 | (0x4E00 + i) >> 12), (char)(0x80 | ((0x4E00 + i) >> 6 & 0x3F)),
                      (char)(0x80 | ((0x4E00 + i) & 0x3F)) };
        text(0, 0, 15, 15, FC_TRANSPARENT, s, 3);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
                ok &= (fb_get_pixel(&card, (int16_t)x, (int16_t)y) == 15) == (x == i % W && y == i / W % H);
    }
    CHECK(ok);
    uint8_t b[4];
    send(b, fc_delete_font(b, sizeof b, 15));
    CHECK(available_memory() == before);
}

static void test_slots(void)
{
    reset();
    for (uint16_t s = 0; s < 5; s++)
        CHECK(fonts_get(s) != nullptr);
    CHECK(fonts_get(0) == &font_fortuna && fonts_get(3) == &font_ibm && fonts_get(4) == &font_tiny5);
    for (uint16_t s = 5; s < FONT_SLOTS + 2; s++)
        CHECK(fonts_get(s) == nullptr);
    CHECK(fonts_get(UINT16_MAX) == nullptr);

    uint8_t fvf[256];
    size_t size = make_test_fvf(fvf, 4);
    // Built-in slots (empty or not) and slots past 15 can't be uploaded into.
    upload(0, fvf, size);
    upload(5, fvf, size);
    upload(16, fvf, size);
    CHECK(fonts_get(0) == &font_fortuna && fonts_get(5) == nullptr && fonts_get(16) == nullptr);
    CHECK(still_in_sync());

    // An occupied slot keeps its font.
    upload_test_font(8);
    const Font *first = fonts_get(8);
    upload(8, fvf, size);
    CHECK(fonts_get(8) == first && still_in_sync());

    // Deleting built-in slots does nothing; deleting an uploaded one frees it.
    uint8_t b[4];
    send(b, fc_delete_font(b, sizeof b, 0));
    send(b, fc_delete_font(b, sizeof b, 16));
    CHECK(fonts_get(0) == &font_fortuna);
    send(b, fc_delete_font(b, sizeof b, 8));
    CHECK(fonts_get(8) == nullptr);
    send(b, fc_delete_font(b, sizeof b, 8));   // empty: nothing happens
    upload_test_font(8);
    CHECK(fonts_get(8) != nullptr);

    // A mode switch empties the uploaded slots; built-ins stay.
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    CHECK(fonts_get(8) == nullptr && fonts_get(0) == &font_fortuna);
}

static void expect_rejected(const uint8_t *fvf, size_t size)
{
    upload(12, fvf, size);
    CHECK(fonts_get(12) == nullptr);
    CHECK(still_in_sync());
}

static void test_bad_files(void)
{
    reset();
    uint32_t before = available_memory();
    uint8_t good[256], bad[256];
    size_t size = make_test_fvf(good, 4);

    memcpy(bad, good, size);
    bad[0] = 'X';                                  // magic
    expect_rejected(bad, size);
    memcpy(bad, good, size);
    bad[2] = 9;                                    // version
    expect_rejected(bad, size);
    memcpy(bad, good, size);
    bad[4] = 0;                                    // width 0
    expect_rejected(bad, size);
    expect_rejected(good, size - 1);               // short
    expect_rejected(good, 5);                      // shorter than the header
    memcpy(bad, good, size);
    bad[size] = 0;
    expect_rejected(bad, size + 1);                // long
    memcpy(bad, good, size);
    bad[9] = 'Z';                                  // replacement in no range
    expect_rejected(bad, size);
    memcpy(bad, good, size);
    fvf_write_range(&(fvf_range){ 'B', 2 }, bad + FVF_HEADER_SIZE);   // overlaps A-C
    expect_rejected(bad, size);
    memcpy(bad, good, size);
    fvf_write_range(&(fvf_range){ 'a', 0 }, bad + FVF_HEADER_SIZE);   // empty range
    expect_rejected(bad, size);
    CHECK(available_memory() == before);   // nothing leaked
}

// ---- Built-in fonts ----------------------------------------------------------

// Converts data/fonts/<name> as fvf-convert does, uploads the result and
// compares every character with the built-in font: the generated sources
// must match the sheets (else: make fonts).
static void check_builtin_matches_sheet(const char *name, const Font *builtin)
{
    reset();
    char path[512];
    snprintf(path, sizeof path, "%s/%s.txt", FORTUNA_FONT_DIR, name);
    FILE *file = fopen(path, "rb");
    CHECK(file != nullptr);
    if (file == nullptr)
        return;
    static char description[64 * 1024];
    size_t len = fread(description, 1, sizeof description - 1, file);
    fclose(file);
    description[len] = '\0';
    static font_description d;
    char error[200];
    CHECK(description_parse(description, &d, error, sizeof error));

    snprintf(path, sizeof path, "%s/%s.png", FORTUNA_FONT_DIR, name);
    int w, h, channels;
    uint8_t *rgba = stbi_load(path, &w, &h, &channels, 4);
    CHECK(rgba != nullptr);
    if (rgba == nullptr)
        return;
    uint8_t *bits = nullptr;
    size_t sheet_size;
    sheet_result result;
    CHECK(sheet_pack(rgba, w, h, &d, &bits, &sheet_size, &result, error, sizeof error));
    stbi_image_free(rgba);

    size_t size = FVF_HEADER_SIZE + (size_t)d.range_count * FVF_RANGE_SIZE + sheet_size;
    uint8_t *fvf = malloc(size);
    fvf_header hd = { .version = FVF_VERSION, .format = FVF_UNCOMPRESSED,
                      .char_width = d.char_width, .char_height = d.char_height,
                      .columns = result.columns, .range_count = (uint8_t)d.range_count,
                      .replacement = d.replacement };
    fvf_write_header(&hd, fvf);
    for (int i = 0; i < d.range_count; i++)
        fvf_write_range(&d.ranges[i], fvf + FVF_HEADER_SIZE + i * FVF_RANGE_SIZE);
    memcpy(fvf + FVF_HEADER_SIZE + (size_t)d.range_count * FVF_RANGE_SIZE, bits, sheet_size);
    free(bits);
    upload(8, fvf, size);
    free(fvf);

    const Font *up = fonts_get(8);
    CHECK(up != nullptr);
    if (up == nullptr)
        return;
    CHECK(up->width == builtin->width && up->height == builtin->height);
    CHECK(up->glyph_count == builtin->glyph_count && up->range_count == builtin->range_count);
    bool same = font_glyph(up, 0x10FFFF) != nullptr
                && memcmp(font_glyph(up, 0x10FFFF), font_glyph(builtin, 0x10FFFF),
                          font_glyph_size(up)) == 0;
    for (int i = 0; i < d.range_count; i++)
        for (uint32_t k = 0; k < d.ranges[i].count; k++) {
            uint32_t cp = d.ranges[i].first + k;
            same &= memcmp(font_glyph(up, cp), font_glyph(builtin, cp), font_glyph_size(up)) == 0;
        }
    if (!same)
        fprintf(stderr, "  built-in font %s differs from data/fonts (run make fonts)\n", name);
    CHECK(same);
}

static void test_builtin_fonts(void)
{
    check_builtin_matches_sheet("fortuna", &font_fortuna);
    check_builtin_matches_sheet("toshiba", &font_toshiba);
    check_builtin_matches_sheet("vga", &font_vga);
    check_builtin_matches_sheet("ibm", &font_ibm);
    check_builtin_matches_sheet("tiny5", &font_tiny5);
}

// Every built-in font with ASCII, Portuguese accents and box drawing.
static void test_text_reference(void)
{
    reset();
    static const char *const names[] = { "fortuna 7x14", "toshiba 8x15", "vga 8x16", "ibm 8x16",
                                         "tiny5 6x9" };
    static const char *const lines[] = {
        "The quick brown fox jumps over the lazy dog 0123456789",
        "Ação, coração, pão, avô, Ébano, ÃÕ äöü ñ ç ¿¡ £¥ ½ ° ± ² µ",
        "┌─┬─┐ ╔═╦═╗ ░▒▓█ ▀▄▌▐ ☺☻♥♦♣♠ ←↑→↓ ∞ ≈ √ π Σ",
        "Missing: € 你 \xFF (replacement)",
    };
    int y = 4;
    for (uint16_t slot = 0; slot < 5; slot++) {
        const Font *f = fonts_get(slot);
        text(4, (int16_t)y, slot, 14, 1, names[slot], (uint16_t)strlen(names[slot]));
        y += f->height + 2;
        for (int i = 0; i < 4; i++, y += f->height)
            text(4, (int16_t)y, slot, (uint8_t)(15 - i), FC_TRANSPARENT, lines[i],
                 (uint16_t)strlen(lines[i]));
        y += 8;
    }
    CHECK(reference_match(&card, "text"));
}

// ---- FPS overlay -------------------------------------------------------------

// What the screen shows, as a framebuffer.
static void screen_of(const Framebuffer *fb, Framebuffer *screen)
{
    CHECK(fb_init(screen, fb->width, fb->height));
    for (int y = 0; y < fb->height; y++) {
        uint8_t *row = &screen->pixels[y * screen->stride];
        memcpy(row, &fb_shown(fb)[y * fb->stride], (size_t)fb->stride);
        fb_fps_overlay_row(fb, y, row);
    }
}

static void swaps_in_one_period(int swaps)
{
    uint8_t b[2];
    for (int i = 0; i < FB_FPS_PERIOD; i++) {
        if (i < swaps)
            send(b, fc_swap(b, sizeof b));
        output_frame();
    }
}

static void test_fps(void)
{
    reset();
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_DOUBLE, FC_RESOLUTION_320X240));
    CHECK(!atomic_load(&card.fps.on));

    // Off: the screen is the buffer, and the counter still runs.
    swaps_in_one_period(30);
    CHECK(card.fps.value == 30);
    Framebuffer screen = {};
    screen_of(&card, &screen);
    CHECK(blank(&screen));
    fb_free(&screen);

    // On: shows the last value at once; 0 swaps give 0.
    send(b, fc_show_fps(b, sizeof b, true));
    CHECK(atomic_load(&card.fps.on));
    swaps_in_one_period(57);
    CHECK(card.fps.value == 57);
    fb_fill_rect(&card, 0, 0, 320, 240, 3);
    send(b, fc_swap(b, sizeof b));
    output_frame();
    screen_of(&card, &screen);
    CHECK(reference_match(&screen, "fps"));
    fb_free(&screen);

    // It survives a mode switch, and the overlay row covers nothing below it.
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    CHECK(atomic_load(&card.fps.on));
    CHECK(fb_fps_on_row(&card, FB_FPS_HEIGHT - 1) && !fb_fps_on_row(&card, FB_FPS_HEIGHT));
    swaps_in_one_period(0);   // ends the period with the swap above
    swaps_in_one_period(0);
    CHECK(card.fps.value == 0);

    // Values above 999 show 999 (a test framebuffer can swap that fast).
    card.fps.value = 1234;
    fb_fps_show(&card, true);
    uint64_t nines[FB_FPS_TEXT_HEIGHT];
    memcpy(nines, card.fps.text, sizeof nines);
    card.fps.value = 999;
    fb_fps_show(&card, true);
    CHECK(memcmp(nines, card.fps.text, sizeof nines) == 0);

    send(b, fc_show_fps(b, sizeof b, false));
    CHECK(!atomic_load(&card.fps.on) && !fb_fps_on_row(&card, 0));
}

// ---- Builders ----------------------------------------------------------------

static bool bytes_are(const uint8_t *buf, int len, const uint8_t *want, int want_len)
{
    return len == want_len && memcmp(buf, want, (size_t)want_len) == 0;
}

static void test_builder_bytes(void)
{
    uint8_t b[32];
    CHECK(bytes_are(b, fc_text(b, sizeof b, -2, 300, 0x0102, 15, FC_TRANSPARENT, "hé", 3),
                    (const uint8_t[]){ 0x28, 0xFE, 0xFF, 0x2C, 0x01, 0x02, 0x01, 15, 255, 3, 0,
                                       'h', 0xC3, 0xA9 },
                    14));
    CHECK(fc_text(b, 13, 0, 0, 0, 0, 0, "hé", 3) == -1);
    const uint8_t fvf[3] = { 'F', 'F', 1 };
    CHECK(bytes_are(b, fc_upload_font(b, sizeof b, 9, fvf, 3),
                    (const uint8_t[]){ 0x11, 9, 0, 3, 0, 0, 0, 'F', 'F', 1 }, 10));
    CHECK(bytes_are(b, fc_delete_font(b, sizeof b, 0x0203), (const uint8_t[]){ 0x13, 3, 2 }, 3));
    CHECK(bytes_are(b, fc_show_fps(b, sizeof b, true), (const uint8_t[]){ 0x2D, 1 }, 2));
    CHECK(bytes_are(b, fc_show_fps(b, sizeof b, false), (const uint8_t[]){ 0x2D, 0 }, 2));
}

int main(void)
{
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));

    test_utf8();
    test_lookup_and_slicing();
    test_draw_char();
    test_text_command();
    test_defragment_moves_font();
    test_split_upload();
    test_large_upload();
    test_slots();
    test_bad_files();
    test_builtin_fonts();
    test_text_reference();
    test_fps();
    test_builder_bytes();

    comm_stop();
    output_stop();
    fb_free(&card);
    return check_exit_code();
}
