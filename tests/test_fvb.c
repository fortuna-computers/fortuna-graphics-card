// Task 12.1: FVB encoding (src/images/fvb.c) and the converter's policy
// (tools/fvb-convert: exact colors, color key, dithering, palette file).
#include "check.h"

#include "convert.h"
#include "framebuffer/palette.h"
#include "images/fvb.h"
#include "palette_file.h"

#include <stdlib.h>
#include <string.h>

// ---- FVB format ----

static void test_header_round_trip(void)
{
    fvb_header h = { FVB_VERSION, 0x1234, 0x0201, 7, FVB_RLE };
    uint8_t bytes[FVB_HEADER_SIZE];
    fvb_write_header(&h, bytes);
    const uint8_t expected[] = { 'F', 'B', 1, 0x34, 0x12, 0x01, 0x02, 7, 1 };
    CHECK(memcmp(bytes, expected, sizeof expected) == 0);

    fvb_header parsed;
    CHECK(fvb_parse_header(bytes, &parsed));
    CHECK(parsed.width == 0x1234 && parsed.height == 0x0201);
    CHECK(parsed.transparent == 7 && parsed.format == FVB_RLE);

    h.transparent = FVB_NO_TRANSPARENCY;
    fvb_write_header(&h, bytes);
    CHECK(fvb_parse_header(bytes, &parsed) && parsed.transparent == FVB_NO_TRANSPARENCY);
}

static void test_header_rejects(void)
{
    const uint8_t good[FVB_HEADER_SIZE] = { 'F', 'B', 1, 1, 0, 1, 0, 255, 0 };
    fvb_header h;
    CHECK(fvb_parse_header(good, &h));
    uint8_t bad[FVB_HEADER_SIZE];

    memcpy(bad, good, sizeof bad); bad[0] = 'X';
    CHECK(!fvb_parse_header(bad, &h));   // magic
    memcpy(bad, good, sizeof bad); bad[2] = 2;
    CHECK(!fvb_parse_header(bad, &h));   // version
    memcpy(bad, good, sizeof bad); bad[8] = 2;
    CHECK(!fvb_parse_header(bad, &h));   // reserved format
    memcpy(bad, good, sizeof bad); bad[7] = 16;
    CHECK(!fvb_parse_header(bad, &h));   // transparent neither 0-15 nor 255
}

static void test_raw_packing(void)
{
    const uint8_t even[] = { 1, 2, 3, 4,
                             0xF, 0, 0xA, 0xB };
    uint8_t out[4];
    CHECK(fvb_raw_size(4, 2) == 4);
    fvb_pack_raw(even, 4, 2, out);
    CHECK(memcmp(out, (const uint8_t[]){ 0x12, 0x34, 0xF0, 0xAB }, 4) == 0);

    // Odd width: each row ends with a zero low nibble.
    const uint8_t odd[] = { 1, 2, 3,
                            4, 5, 6 };
    CHECK(fvb_raw_size(3, 2) == 4);
    fvb_pack_raw(odd, 3, 2, out);
    CHECK(memcmp(out, (const uint8_t[]){ 0x12, 0x30, 0x45, 0x60 }, 4) == 0);

    CHECK(fvb_raw_size(1, 1) == 1);
    CHECK(fvb_raw_size(65535, 65535) == (size_t)32768 * 65535);
}

static void test_rle(void)
{
    uint8_t out[64];

    // One pixel.
    CHECK(fvb_encode_rle((const uint8_t[]){ 9 }, 1, 1, out) == 1 && out[0] == 0x09);

    // A run of 16 fits one byte; 17 splits 16 + 1.
    uint8_t row[17];
    memset(row, 5, sizeof row);
    CHECK(fvb_encode_rle(row, 16, 1, out) == 1 && out[0] == 0xF5);
    CHECK(fvb_encode_rle(row, 17, 1, out) == 2 && out[0] == 0xF5 && out[1] == 0x05);

    // Runs never cross rows, even with the same color.
    const uint8_t two_rows[] = { 3, 3, 3,
                                 3, 3, 7 };
    CHECK(fvb_encode_rle(two_rows, 3, 2, out) == 3);
    CHECK(memcmp(out, (const uint8_t[]){ 0x23, 0x13, 0x07 }, 3) == 0);

    // Worst case: every pixel differs from its neighbor, one byte per pixel.
    const uint8_t alternating[] = { 0, 1, 0, 1, 0, 1 };
    CHECK(fvb_encode_rle(alternating, 6, 1, out) == 6);
}

// ---- Converter ----

// An RGBA image whose pixels are card colors (by index) or transparent (-1,
// with the given RGB).
static uint8_t *rgba_from(const int *colors, size_t count, uint32_t transparent_rgb)
{
    uint8_t *rgba = malloc(4 * count);
    for (size_t i = 0; i < count; i++) {
        uint32_t rgb = colors[i] < 0 ? transparent_rgb : fb_palette[colors[i]];
        rgba[4 * i + 0] = (uint8_t)(rgb >> 16);
        rgba[4 * i + 1] = (uint8_t)(rgb >> 8);
        rgba[4 * i + 2] = (uint8_t)rgb;
        rgba[4 * i + 3] = colors[i] < 0 ? 0 : 255;
    }
    return rgba;
}

static bool convert(const uint8_t *rgba, int w, int h, dither_mode dither, int transparent,
                    uint8_t *indices, convert_result *result, char *error)
{
    convert_options options = { dither, transparent };
    error[0] = '\0';
    return convert_rgba(rgba, w, h, &options, indices, result, error, 256);
}

static void test_exact_colors(void)
{
    int colors[16];
    for (int i = 0; i < 16; i++)
        colors[i] = 15 - i;
    uint8_t *rgba = rgba_from(colors, 16, 0);
    uint8_t indices[16];
    convert_result result;
    char error[256];
    CHECK(convert(rgba, 4, 4, DITHER_NONE, CONVERT_AUTO_TRANSPARENT, indices, &result, error));
    for (int i = 0; i < 16; i++)
        CHECK(indices[i] == 15 - i);
    CHECK(result.transparent == FVB_NO_TRANSPARENCY && result.transparent_pixels == 0);

    // Dithering leaves palette-exact images alone.
    CHECK(convert(rgba, 4, 4, DITHER_FLOYD_STEINBERG, CONVERT_AUTO_TRANSPARENT,
                  indices, &result, error));
    for (int i = 0; i < 16; i++)
        CHECK(indices[i] == 15 - i);
    CHECK(convert(rgba, 4, 4, DITHER_ORDERED, CONVERT_AUTO_TRANSPARENT,
                  indices, &result, error));
    for (int i = 0; i < 16; i++)
        CHECK(indices[i] == 15 - i);
    free(rgba);
}

static void test_off_palette_fails_without_dither(void)
{
    int colors[] = { 0, 1, 2, 3 };
    uint8_t *rgba = rgba_from(colors, 4, 0);
    rgba[4 * 3 + 0] = 0x12;   // pixel (1, 1): color 3 #003DC2 becomes #123DC2
    uint8_t indices[4];
    convert_result result;
    char error[256];
    CHECK(!convert(rgba, 2, 2, DITHER_NONE, CONVERT_AUTO_TRANSPARENT, indices, &result, error));
    CHECK(strstr(error, "(1, 1)") != nullptr);
    CHECK(strstr(error, "#123DC2") != nullptr);
    CHECK(strstr(error, "1 pixels") != nullptr);
    free(rgba);
}

static void test_color_key(void)
{
    // Transparent pixels all hold card color 5's RGB: 5 is the transparent color.
    int colors[] = { 1, -1, -1, 2 };
    uint8_t *rgba = rgba_from(colors, 4, fb_palette[5]);
    uint8_t indices[4];
    convert_result result;
    char error[256];
    CHECK(convert(rgba, 2, 2, DITHER_NONE, CONVERT_AUTO_TRANSPARENT, indices, &result, error));
    CHECK(result.transparent == 5 && result.transparent_pixels == 2);
    CHECK(memcmp(indices, (const uint8_t[]){ 1, 5, 5, 2 }, 4) == 0);

    // Key not in the palette: error.
    free(rgba);
    rgba = rgba_from(colors, 4, 0x123456);
    CHECK(!convert(rgba, 2, 2, DITHER_NONE, CONVERT_AUTO_TRANSPARENT, indices, &result, error));
    CHECK(strstr(error, "#123456") != nullptr);

    // Transparent pixels with different RGB: error, unless --transparent picks.
    rgba[4 * 2 + 0] = 0x99;
    CHECK(!convert(rgba, 2, 2, DITHER_NONE, CONVERT_AUTO_TRANSPARENT, indices, &result, error));
    CHECK(strstr(error, "different colors") != nullptr);
    CHECK(convert(rgba, 2, 2, DITHER_NONE, 0, indices, &result, error));
    CHECK(result.transparent == 0 && result.transparent_pixels == 2);
    CHECK(memcmp(indices, (const uint8_t[]){ 1, 0, 0, 2 }, 4) == 0);

    // Alpha threshold: 127 is transparent, 128 opaque.
    rgba[4 * 1 + 3] = 127;
    rgba[4 * 2 + 3] = 128;
    rgba[4 * 2 + 0] = (uint8_t)(fb_palette[9] >> 16);
    rgba[4 * 2 + 1] = (uint8_t)(fb_palette[9] >> 8);
    rgba[4 * 2 + 2] = (uint8_t)fb_palette[9];
    CHECK(convert(rgba, 2, 2, DITHER_NONE, 4, indices, &result, error));
    CHECK(result.transparent_pixels == 1);
    CHECK(memcmp(indices, (const uint8_t[]){ 1, 4, 9, 2 }, 4) == 0);
    free(rgba);
}

static void test_transparent_option_without_alpha(void)
{
    int colors[] = { 3, 3 };
    uint8_t *rgba = rgba_from(colors, 2, 0);
    uint8_t indices[2];
    convert_result result;
    char error[256];
    CHECK(convert(rgba, 2, 1, DITHER_NONE, 3, indices, &result, error));
    CHECK(result.transparent == 3 && result.transparent_pixels == 0);
    free(rgba);
}

// A 16x16 flat mid color, dithered: only the two nearest card colors appear,
// mixed in roughly the right proportion.
static void check_dither_mix(dither_mode dither)
{
    enum { W = 16, H = 16 };
    uint8_t rgba[W * H * 4];
    for (int i = 0; i < W * H; i++) {
        rgba[4 * i + 0] = 0x80;   // halfway between red 0x00 and 0xFF
        rgba[4 * i + 1] = 0;
        rgba[4 * i + 2] = 0;
        rgba[4 * i + 3] = 255;
    }
    uint8_t indices[W * H];
    convert_result result;
    char error[256];
    CHECK(convert(rgba, W, H, dither, CONVERT_AUTO_TRANSPARENT, indices, &result, error));
    int black = 0, red = 0;
    for (int i = 0; i < W * H; i++) {
        black += indices[i] == 0;
        red += indices[i] == 8;
    }
    CHECK(black + red == W * H);
    CHECK(red > W * H * 2 / 5 && red < W * H * 3 / 5);
}

static void test_dithering(void)
{
    check_dither_mix(DITHER_FLOYD_STEINBERG);
    check_dither_mix(DITHER_ORDERED);
}

// The checked-in GrafX2 palette matches the card's.
static void test_palette_file(void)
{
    FILE *generated = tmpfile();
    CHECK(generated != nullptr && palette_write_jasc(generated));
    rewind(generated);
    char now[1024] = { 0 };
    size_t now_size = fread(now, 1, sizeof now - 1, generated);
    fclose(generated);

    FILE *committed = fopen(FORTUNA_PALETTE_FILE, "r");
    CHECK(committed != nullptr);
    char saved[1024] = { 0 };
    size_t saved_size = committed ? fread(saved, 1, sizeof saved - 1, committed) : 0;
    if (committed)
        fclose(committed);
    CHECK(now_size == saved_size && memcmp(now, saved, now_size) == 0);
    CHECK(strncmp(now, "JASC-PAL\n0100\n16\n0 0 0\n", 23) == 0);
}

int main(void)
{
    test_header_round_trip();
    test_header_rejects();
    test_raw_packing();
    test_rle();
    test_exact_colors();
    test_off_palette_fails_without_dither();
    test_color_key();
    test_transparent_option_without_alpha();
    test_dithering();
    test_palette_file();
    return check_exit_code();
}
