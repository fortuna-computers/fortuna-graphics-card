#include "picture.h"

#include "fortuna_client.h"

static const FcPoint star[] = {
    {560, 262}, {595, 372}, {502, 304}, {618, 304}, {525, 372},
};

// Bottom half, right of the diagonal: a grid of white dots (one pixel
// list), a grid of dots in every color (one list with colors), a single
// pixel and an open zigzag polyline.

static const FcPoint zigzag[] = {
    {150, 340}, {170, 320}, {190, 340}, {210, 320}, {230, 340},
};

// Images, between the zigzag and the circles: a 16x16 arrow sprite (raw
// FVB, color 0 transparent) in every orientation, a striped banner (RLE
// FVB) and a block of raw pixels. The FVB files are built here, since the
// host build has no images module.
enum { SPRITE = 16, SPRITE_SLOT = 0, BANNER_W = 64, BANNER_H = 10, BANNER_SLOT = 1,
       RAW_W = 31, RAW_H = 16 };

static uint8_t sprite_pixel(int x, int y)
{
    if (x >= 1 && x <= 3 && y >= 1 && y <= 3)
        return 15;   // white mark: shows which way the sprite was flipped
    int dy = 2 * y - 15 < 0 ? 15 - 2 * y : 2 * y - 15;   // distance from the middle, doubled
    if (x >= 8 && dy <= 2 * (15 - x))
        return 8;    // red arrowhead
    if (x >= 1 && x < 8 && y >= 6 && y <= 9)
        return 12;   // orange shaft
    return 0;
}

// FVB header (doc/modules/images.md).
static uint8_t *fvb_header(uint8_t *p, uint16_t w, uint16_t h, uint8_t transparent,
                           uint8_t format)
{
    const uint8_t header[9] = { 'F', 'B', 1, (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)h,
                                (uint8_t)(h >> 8), transparent, format };
    for (int i = 0; i < 9; i++)
        *p++ = header[i];
    return p;
}

static size_t sprite_fvb(uint8_t *out)
{
    uint8_t *p = fvb_header(out, SPRITE, SPRITE, 0, 0);
    for (int y = 0; y < SPRITE; y++)
        for (int x = 0; x < SPRITE; x += 2)
            *p++ = (uint8_t)(sprite_pixel(x, y) << 4 | sprite_pixel(x + 1, y));
    return (size_t)(p - out);
}

// Four runs of 16 pixels per row (RLE byte: length - 1, then color).
static size_t banner_fvb(uint8_t *out)
{
    uint8_t *p = fvb_header(out, BANNER_W, BANNER_H, 255, 1);
    for (int y = 0; y < BANNER_H; y++)
        for (int run = 0; run < BANNER_W / 16; run++)
            *p++ = (uint8_t)(0xF0 | ((y + 4 * run) % 15 + 1));
    return (size_t)(p - out);
}

// Diagonal color bands; odd width, so each row ends in a padding nibble.
static void raw_block(uint8_t *out)
{
    for (int y = 0; y < RAW_H; y++)
        for (int x = 0; x < RAW_W; x += 2) {
            uint8_t a = (uint8_t)((x + y) / 3 % 16);
            uint8_t b = x + 1 < RAW_W ? (uint8_t)((x + 1 + y) / 3 % 16) : 0;
            *out++ = (uint8_t)(a << 4 | b);
        }
}

// Text: built-in fonts over the color bars (opaque and transparent
// background) and under the images, plus a tiny uploaded digits font: 3x5
// digits in 4x6 cells, '?' as the replacement character. Built here, like
// the FVB files.
enum { DIGITS_SLOT = 8, DIGIT_W = 4, DIGIT_H = 6, DIGIT_CHARS = 11 };

static const char *const digit_rows[DIGIT_CHARS][5] = {
    { "###", "#.#", "#.#", "#.#", "###" }, { ".#.", "##.", ".#.", ".#.", "###" },
    { "###", "..#", "###", "#..", "###" }, { "###", "..#", ".##", "..#", "###" },
    { "#.#", "#.#", "###", "..#", "..#" }, { "###", "#..", "###", "..#", "###" },
    { "###", "#..", "###", "#.#", "###" }, { "###", "..#", ".#.", ".#.", ".#." },
    { "###", "#.#", "###", "#.#", "###" }, { "###", "#.#", "###", "..#", "###" },
    { "##.", "..#", ".#.", "...", ".#." },   // ?
};

// FVF (doc/modules/fonts.md): header, ranges '0'-'9' and '?', then the
// sheet, all characters in one row.
static size_t digits_fvf(uint8_t *out)
{
    enum { STRIDE = (DIGIT_CHARS * DIGIT_W + 7) / 8 };
    const uint8_t head[13 + 2 * 6] = {
        'F', 'F', 1, 0, DIGIT_W, DIGIT_H, DIGIT_CHARS, 0, 2, '?', 0, 0, 0,
        '0', 0, 0, 0, 10, 0,
        '?', 0, 0, 0, 1, 0,
    };
    size_t n = 0;
    for (; n < sizeof head; n++)
        out[n] = head[n];
    for (int i = 0; i < STRIDE * DIGIT_H; i++)
        out[n + (size_t)i] = 0;
    for (int c = 0; c < DIGIT_CHARS; c++)
        for (int y = 0; y < 5; y++)
            for (int x = 0; x < 3; x++)
                if (digit_rows[c][y][x] == '#') {
                    int px = c * DIGIT_W + x;
                    out[n + (size_t)(y * STRIDE + px / 8)] |= (uint8_t)(0x80 >> (px % 8));
                }
    return n + STRIDE * DIGIT_H;
}

#define TEXT(x, y, slot, fg, bg, s) ADD(fc_text, x, y, slot, fg, bg, s, sizeof(s) - 1)

// Appends one command; the macro keeps each call readable and stops at the
// first command that doesn't fit.
#define ADD(builder, ...)                                       \
    do {                                                        \
        int n_ = builder(buf + len, max - len, __VA_ARGS__);    \
        if (n_ < 0)                                             \
            return -1;                                          \
        len += (size_t)n_;                                      \
    } while (0)

int picture_build(uint8_t *buf, size_t max)
{
    if (buf == nullptr)
        return -1;
    size_t len = 0;
    const int16_t w = PICTURE_WIDTH, h = PICTURE_HEIGHT;

    ADD(fc_clear, 0);
    // Scroll (0x2E): a ringed disc drawn at (73, 300), then the screen moved
    // 13 right (odd: half-byte shift) and 120 down, so it shows in the
    // bottom-left corner, under the diagonal, at (60, 420).
    ADD(fc_circle, 73, 300, 20, 12, true);
    ADD(fc_rect, 49, 276, 49, 49, 15, false);
    ADD(fc_scroll, -13, -120, 0);
    const int16_t bar = w / 16;
    for (int16_t color = 0; color < 16; color++)
        ADD(fc_rect, (int16_t)(color * bar), 0, bar, h / 2, (uint8_t)color, true);
    ADD(fc_rect, 0, 0, w, h, 15, false);
    ADD(fc_line, 0, h / 2, h / 2 - 1, h - 1, 14);

    for (int16_t r = 10; r <= 50; r += 10)
        ADD(fc_circle, 400, 330, r, (uint8_t)(r / 10 + 8), false);
    ADD(fc_circle, 400, 430, 35, 5, true);
    ADD(fc_circle, 400, 430, 35, 15, false);
    ADD(fc_polyline, star, 5, 14, true);
    ADD(fc_rect, 480, 395, 140, 70, 4, true);
    ADD(fc_rect, 480, 395, 140, 70, 15, false);
    for (int16_t i = 0; i < 8; i++)
        ADD(fc_line, 490, 455, (int16_t)(500 + i * 16), 405, (uint8_t)(i + 8));

    // Widgets (0x2F-0x31), between the fonts and the cyan disc: a raised
    // button with a focus ring, a sunken box, dotted separators.
    ADD(fc_rect, 286, 344, 58, 22, 5, true);
    ADD(fc_bevel_rect, 286, 344, 58, 22, 15, 1);
    ADD(fc_dotted_rect, 289, 347, 52, 16, 0);
    ADD(fc_rect, 286, 374, 58, 22, 3, true);
    ADD(fc_bevel_rect, 286, 374, 58, 22, 1, 15);
    ADD(fc_dotted_line, 286, 404, 343, 404, 15);
    ADD(fc_dotted_line, 314, 466, 314, 410, 15);

    FcPoint dots[16 * 4];
    FcPixel rainbow[16 * 4];
    for (int16_t i = 0; i < 16 * 4; i++) {
        int16_t x = (int16_t)(150 + i % 16 * 4), row = i / 16;
        dots[i] = (FcPoint){ x, (int16_t)(270 + row * 3) };
        rainbow[i] = (FcPixel){ x, (int16_t)(290 + row * 3), (uint8_t)(i % 16) };
    }
    ADD(fc_pixels, dots, 16 * 4, 15);
    ADD(fc_pixels_colored, rainbow, 16 * 4);
    ADD(fc_pixel, 220, 280, 10);
    ADD(fc_polyline, zigzag, sizeof zigzag / sizeof zigzag[0], 11, false);

    // Images. Deleting first lets the picture be sent again without a mode
    // switch (uploads into a slot in use are rejected).
    uint8_t file[9 + SPRITE * SPRITE / 2];
    ADD(fc_delete_image, SPRITE_SLOT);
    ADD(fc_delete_image, BANNER_SLOT);
    ADD(fc_upload_image, SPRITE_SLOT, file, (uint32_t)sprite_fvb(file));
    ADD(fc_upload_image, BANNER_SLOT, file, (uint32_t)banner_fvb(file));
    // Top row: as uploaded (0x29), then rotated 90, 180, 270 degrees.
    ADD(fc_image, 252, 252, SPRITE_SLOT);
    for (int r = 1; r < 4; r++)
        ADD(fc_image_advanced, (int16_t)(252 + r * 20), 252, SPRITE_SLOT,
            &(FcImageOptions){ .rotation = (FcRotation)r });
    // Second row: flipped horizontally, vertically, horizontally + 90
    // degrees, and the top-left quarter alone.
    const FcImageOptions second[] = {
        { .flip_h = true },
        { .flip_v = true },
        { .flip_h = true, .rotation = FC_ROTATE_90 },
        { .region = true, .rx = 0, .ry = 0, .rw = 8, .rh = 8 },
    };
    for (int i = 0; i < 4; i++)
        ADD(fc_image_advanced, (int16_t)(252 + i * 20), 272, SPRITE_SLOT, &second[i]);
    ADD(fc_image, 252, 296, BANNER_SLOT);
    uint8_t raw[(RAW_W + 1) / 2 * RAW_H];
    raw_block(raw);
    ADD(fc_raw_pixels, 252, 312, RAW_W, RAW_H, raw);

    // Text (0x28).
    TEXT(232, 140, FC_FONT_VGA, 15, 0, " Fortuna Graphics Card ");
    TEXT(232, 164, FC_FONT_FORTUNA, 0, FC_TRANSPARENT, "Ação! ÃÕ ░▒▓█ ┌─┬─┐ ☺♥♦♣♠");
    TEXT(180, 360, FC_FONT_FORTUNA, 15, FC_TRANSPARENT, "fortuna 7x14");
    TEXT(180, 376, FC_FONT_TOSHIBA, 7, FC_TRANSPARENT, "toshiba 8x15");
    TEXT(180, 393, FC_FONT_VGA, 6, FC_TRANSPARENT, "vga 8x16");
    TEXT(180, 411, FC_FONT_IBM, 13, 2, "ibm 8x16");
    TEXT(180, 448, FC_FONT_TINY5, 11, FC_TRANSPARENT, "tiny5 6x9 ╭─╮ ✓ ❯");
    ADD(fc_delete_font, DIGITS_SLOT);
    uint8_t fvf[64];
    ADD(fc_upload_font, DIGITS_SLOT, fvf, (uint32_t)digits_fvf(fvf));
    TEXT(180, 432, DIGITS_SLOT, 14, FC_TRANSPARENT, "1234567890 42!");
    return (int)len;
}
