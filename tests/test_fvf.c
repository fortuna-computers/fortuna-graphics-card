// Task 12.2: FVF format (src/fonts/fvf.c) and the font converter's policy
// (tools/fvf-convert: description file, sheet packing).
#include "check.h"

#include "description.h"
#include "fonts/fvf.h"
#include "sheet.h"

#include <stdlib.h>
#include <string.h>

// ---- FVF format ----

static void test_header_round_trip(void)
{
    fvf_header h = { FVF_VERSION, FVF_UNCOMPRESSED, 7, 14, 0x0102, 3, 0x0010FFFF };
    uint8_t bytes[FVF_HEADER_SIZE];
    fvf_write_header(&h, bytes);
    const uint8_t expected[] = { 'F', 'F', 1, 0, 7, 14, 0x02, 0x01, 3, 0xFF, 0xFF, 0x10, 0x00 };
    CHECK(memcmp(bytes, expected, sizeof expected) == 0);

    fvf_header parsed;
    CHECK(fvf_parse_header(bytes, &parsed));
    CHECK(parsed.char_width == 7 && parsed.char_height == 14 && parsed.columns == 0x0102);
    CHECK(parsed.range_count == 3 && parsed.replacement == 0x10FFFF);
}

static void test_header_rejects(void)
{
    const uint8_t good[FVF_HEADER_SIZE] = { 'F', 'F', 1, 0, 8, 16, 16, 0, 1, '?', 0, 0, 0 };
    fvf_header h;
    CHECK(fvf_parse_header(good, &h));
    uint8_t bad[FVF_HEADER_SIZE];

    memcpy(bad, good, sizeof bad); bad[1] = 'B';
    CHECK(!fvf_parse_header(bad, &h));   // magic (FVB's)
    memcpy(bad, good, sizeof bad); bad[2] = 2;
    CHECK(!fvf_parse_header(bad, &h));   // version
    memcpy(bad, good, sizeof bad); bad[3] = 1;
    CHECK(!fvf_parse_header(bad, &h));   // reserved format
    memcpy(bad, good, sizeof bad); bad[4] = 0;
    CHECK(!fvf_parse_header(bad, &h));   // zero width
    memcpy(bad, good, sizeof bad); bad[5] = 0;
    CHECK(!fvf_parse_header(bad, &h));   // zero height
    memcpy(bad, good, sizeof bad); bad[6] = 0;
    CHECK(!fvf_parse_header(bad, &h));   // zero columns
    memcpy(bad, good, sizeof bad); bad[8] = 0;
    CHECK(!fvf_parse_header(bad, &h));   // no ranges
    memcpy(bad, good, sizeof bad); bad[11] = 0x11;
    CHECK(!fvf_parse_header(bad, &h));   // replacement beyond U+10FFFF
}

static void test_range(void)
{
    uint8_t bytes[FVF_RANGE_SIZE];
    fvf_write_range(&(fvf_range){ 0x2500, 0x80 }, bytes);
    CHECK(memcmp(bytes, (const uint8_t[]){ 0x00, 0x25, 0, 0, 0x80, 0 }, FVF_RANGE_SIZE) == 0);
    fvf_range r;
    CHECK(fvf_parse_range(bytes, &r) && r.first == 0x2500 && r.count == 0x80);

    fvf_write_range(&(fvf_range){ 0x10FFFF, 1 }, bytes);
    CHECK(fvf_parse_range(bytes, &r));        // last code point
    fvf_write_range(&(fvf_range){ 0x10FFFF, 2 }, bytes);
    CHECK(!fvf_parse_range(bytes, &r));       // reaches beyond it
    fvf_write_range(&(fvf_range){ 'A', 0 }, bytes);
    CHECK(!fvf_parse_range(bytes, &r));       // empty
}

static void test_sheet_size(void)
{
    fvf_header h = { .char_width = 7, .char_height = 14, .columns = 16 };
    CHECK(fvf_sheet_stride(&h) == 14);                  // 112 pixels
    CHECK(fvf_sheet_size(&h, 95) == 6 * 14 * 14);       // 6 rows, last one partial
    h.columns = 3;
    CHECK(fvf_sheet_stride(&h) == 3);                   // 21 pixels, padded
    CHECK(fvf_sheet_size(&h, 3) == 14 * 3);
}

// ---- Description file ----

static bool parses(const char *text, font_description *d)
{
    char error[200];
    bool ok = description_parse(text, d, error, sizeof error);
    if (!ok)
        fprintf(stderr, "  (description error: %s)\n", error);
    return ok;
}

// Fails with an error that contains `expected`.
static bool rejects(const char *text, const char *expected)
{
    font_description d;
    char error[200];
    if (description_parse(text, &d, error, sizeof error))
        return false;
    if (strstr(error, expected) == nullptr) {
        fprintf(stderr, "  (got error '%s', expected '%s')\n", error, expected);
        return false;
    }
    return true;
}

static void test_description(void)
{
    font_description d;
    CHECK(parses("# 7x14 terminal font\n"
                 "size 7x14\n"
                 "\n"
                 "replacement ?\n"
                 "range U+0020 U+007E\n"
                 "  range\tÀ ÿ  \r\n"
                 "range U+2500 U+257F\n", &d));
    CHECK(d.char_width == 7 && d.char_height == 14);
    CHECK(d.replacement == '?');
    CHECK(d.range_count == 3);
    CHECK(d.ranges[0].first == 0x20 && d.ranges[0].count == 95);
    CHECK(d.ranges[1].first == 0xC0 && d.ranges[1].count == 64);
    CHECK(d.ranges[2].first == 0x2500 && d.ranges[2].count == 128);
    CHECK(d.char_count == 95 + 64 + 128);

    // Ranges keep their order; lowercase hex, 6 digits, one-character ranges,
    // 4-byte UTF-8, a byte order mark and no final newline are fine.
    CHECK(parses("\xEF\xBB\xBFsize 8x16\nreplacement U+fffd\nrange z z\n"
                 "range U+00FFFD U+FFFD\nrange A Z\nrange 😀 😀", &d));
    CHECK(d.range_count == 4 && d.replacement == 0xFFFD);
    CHECK(d.ranges[0].first == 'z' && d.ranges[0].count == 1);
    CHECK(d.ranges[2].first == 'A' && d.ranges[3].first == 0x1F600);
    CHECK(d.char_count == 1 + 1 + 26 + 1);
}

static void test_description_rejects(void)
{
    const char *ok_tail = "replacement ?\nrange U+0020 U+007E\n";
    char text[300];

    CHECK(rejects("size 7x14\nrange A Z\n", "missing 'replacement"));
    CHECK(rejects("replacement A\nrange A Z\n", "missing 'size"));
    CHECK(rejects("size 7x14\nreplacement ?\n", "missing 'range"));
    CHECK(rejects("size 7x14\nreplacement ?\nrange A Z\n", "replacement character U+003F is in none"));
    CHECK(rejects("size 7x14\nsize 7x14\n", "line 2: size given twice"));
    CHECK(rejects("size 7x14\nreplacement A\nreplacement A\n", "line 3: replacement given twice"));
    CHECK(rejects("font 7x14\n", "line 1: unknown keyword 'font'"));
    CHECK(rejects("size 7x14 extra\n", "usage: size"));
    CHECK(rejects("range A\n", "usage: range"));
    CHECK(rejects("range A B C D E\n", "too many words"));

    const char *bad_sizes[] = { "7", "7x", "x14", "0x14", "7x256", "7X14", "-7x14", "7x14x2", "1000x1" };
    for (size_t i = 0; i < sizeof bad_sizes / sizeof bad_sizes[0]; i++) {
        snprintf(text, sizeof text, "size %s\n%s", bad_sizes[i], ok_tail);
        CHECK(rejects(text, "line 1: size"));
    }
    snprintf(text, sizeof text, "size 255x1\n%s", ok_tail);
    CHECK(parses(text, &(font_description){}));

    const char *bad_chars[] = { "AB", "U+41", "U+0000041", "U+00G1", "U+", "\xC3", "\xC0\x80",
                                "\xE2\x82", "é!" };
    for (size_t i = 0; i < sizeof bad_chars / sizeof bad_chars[0]; i++) {
        snprintf(text, sizeof text, "size 7x14\nreplacement %s\n", bad_chars[i]);
        CHECK(rejects(text, "line 2: '"));
    }
    CHECK(rejects("range U+D800 U+D800\n", "not a Unicode code point"));   // surrogate
    CHECK(rejects("range U+110000 U+110000\n", "not a Unicode code point"));

    CHECK(rejects("range Z A\n", "ends before it starts"));
    CHECK(rejects("range U+0000 U+FFFF\n", "more than 65535"));
    CHECK(parses("size 8x8\nreplacement U+0000\nrange U+0000 U+FFFE\n", &(font_description){}));
    CHECK(rejects("range A Z\nrange a z\nrange M M\n", "line 3: range M M overlaps range 1"));
    CHECK(rejects("range B Z\nrange A B\n", "overlaps"));

    char *many = malloc(256 * 20 + 1);
    many[0] = '\0';
    for (int i = 0; i < 256; i++)
        snprintf(many + strlen(many), 21, "range U+%04X U+%04X\n", 0x100 + i, 0x100 + i);
    CHECK(rejects(many, "line 256: more than 255 ranges"));
    free(many);

    char long_line[300];
    memset(long_line, ' ', sizeof long_line);
    long_line[sizeof long_line - 1] = '\0';
    CHECK(rejects(long_line, "line 1: longer than"));
}

// ---- Sheet packing ----

// A sheet drawn as text: '#' = opaque (ink), '.' = transparent, 'w' = opaque
// white (ink: only alpha matters).
static uint8_t *sheet_from_text(const char *rows[], int w, int h)
{
    uint8_t *rgba = malloc((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint8_t *p = rgba + ((size_t)y * w + x) * 4;
            char c = rows[y][x];
            uint8_t v = c == 'w' ? 255 : 0;
            p[0] = p[1] = p[2] = v;
            p[3] = c == '.' ? 0 : 255;
        }
    }
    return rgba;
}

static void test_sheet_pack(void)
{
    // 3x2 characters, 3 per row, 5 characters: the sixth cell is unused.
    // Row stride: 9 pixels -> 2 bytes.
    const char *rows[] = {
        "#.#.w.###",
        ".#.#.#...",
        "#..##.#.#",   // last cell (columns 6-8) has 2 ink pixels, dropped
        "..#..#...",
    };
    font_description d;
    CHECK(parses("size 3x2\nreplacement A\nrange A E\n", &d));
    uint8_t *rgba = sheet_from_text(rows, 9, 4);
    uint8_t *bits = nullptr;
    size_t size = 0;
    sheet_result result;
    char error[200];
    CHECK(sheet_pack(rgba, 9, 4, &d, &bits, &size, &result, error, sizeof error));
    CHECK(result.columns == 3 && result.dropped_ink == 2);
    CHECK(size == 4 * 2);
    const uint8_t expected[] = {
        0xAB, 0x80,   // #.#.w.### -> 1010 1011 1.......
        0x54, 0x00,   // .#.#.#... -> 0101 0100 0
        0x98, 0x00,   // #..##.--- -> 1001 1000 0 (unused cell cleared)
        0x24, 0x00,   // ..#..#--- -> 0010 0100 0
    };
    CHECK(bits != nullptr && memcmp(bits, expected, sizeof expected) == 0);
    free(bits);

    // Extra rows below the last character are dropped too.
    CHECK(parses("size 3x2\nreplacement A\nrange A C\n", &d));
    CHECK(sheet_pack(rgba, 9, 4, &d, &bits, &size, &result, error, sizeof error));
    CHECK(size == 2 * 2 && result.dropped_ink == 7);
    CHECK(bits != nullptr && memcmp(bits, expected, 4) == 0);
    free(bits);
    free(rgba);
}

static bool pack_fails(const char *rows[], int w, int h, const char *description,
                       const char *expected)
{
    font_description d;
    if (!parses(description, &d))
        return false;
    uint8_t *rgba = sheet_from_text(rows, w, h);
    uint8_t *bits = nullptr;
    size_t size;
    sheet_result result;
    char error[200];
    bool ok = sheet_pack(rgba, w, h, &d, &bits, &size, &result, error, sizeof error);
    free(rgba);
    free(bits);
    if (ok)
        return false;
    if (strstr(error, expected) == nullptr) {
        fprintf(stderr, "  (got error '%s', expected '%s')\n", error, expected);
        return false;
    }
    return true;
}

static void test_sheet_rejects(void)
{
    const char *rows[] = { "#.#.#.#", "#.#.#.#", "#.#.#.#" };
    CHECK(pack_fails(rows, 7, 2, "size 2x2\nreplacement A\nrange A A\n", "7x2 sheet is not"));
    CHECK(pack_fails(rows, 6, 3, "size 2x2\nreplacement A\nrange A A\n", "6x3 sheet is not"));
    CHECK(pack_fails(rows, 6, 2, "size 2x2\nreplacement A\nrange A D\n",
                     "4 characters need 2 rows of 3, the sheet has 1"));
    const char *solid[] = { "wwww", "wwww" };
    CHECK(pack_fails(solid, 4, 2, "size 2x2\nreplacement A\nrange A B\n", "no background"));
}

// A fully opaque sheet is read by brightness: white ('w') is ink, black ('#')
// background.
static void test_sheet_brightness(void)
{
    const char *rows[] = { "w##w", "#ww#" };
    font_description d;
    CHECK(parses("size 2x2\nreplacement A\nrange A B\n", &d));
    uint8_t *rgba = sheet_from_text(rows, 4, 2);
    uint8_t *bits = nullptr;
    size_t size = 0;
    sheet_result result;
    char error[200];
    CHECK(sheet_pack(rgba, 4, 2, &d, &bits, &size, &result, error, sizeof error));
    CHECK(result.ink_from_brightness);
    CHECK(size == 2 && bits != nullptr && bits[0] == 0x90 && bits[1] == 0x60);
    free(bits);

    // One transparent pixel: alpha decides, so '#' and 'w' are both ink.
    const char *mixed[] = { "w##.", "#ww#" };
    free(rgba);
    rgba = sheet_from_text(mixed, 4, 2);
    CHECK(sheet_pack(rgba, 4, 2, &d, &bits, &size, &result, error, sizeof error));
    CHECK(!result.ink_from_brightness);
    CHECK(bits != nullptr && bits[0] == 0xE0 && bits[1] == 0xF0);
    free(bits);
    free(rgba);
}

int main(void)
{
    test_header_round_trip();
    test_header_rejects();
    test_range();
    test_sheet_size();
    test_description();
    test_description_rejects();
    test_sheet_pack();
    test_sheet_rejects();
    test_sheet_brightness();
    return check_exit_code();
}
