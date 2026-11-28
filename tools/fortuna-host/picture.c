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
    return (int)len;
}
