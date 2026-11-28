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
    return (int)len;
}
