#include "skeleton.h"

static const FbPoint star[] = {
    {560, 262}, {595, 372}, {502, 304}, {618, 304}, {525, 372},
};

void skeleton_draw(Framebuffer *fb)
{
    fb_clear(fb, 0);

    int bar_width = fb->width / 16;
    for (int color = 0; color < 16; color++)
        fb_fill_rect(fb, (int16_t)(color * bar_width), 0, (int16_t)bar_width,
                     (int16_t)(fb->height / 2), (uint8_t)color);

    fb_rect(fb, 0, 0, fb->width, fb->height, 15);
    fb_line(fb, 0, (int16_t)(fb->height / 2), (int16_t)(fb->height / 2 - 1),
            (int16_t)(fb->height - 1), 14);

    // Primitives showcase in the bottom half (task 6.3).
    for (int16_t r = 10; r <= 50; r += 10)
        fb_circle(fb, 400, 330, r, (uint8_t)(r / 10 + 8));
    fb_fill_circle(fb, 400, 430, 35, 5);
    fb_circle(fb, 400, 430, 35, 15);
    fb_fill_polygon(fb, star, 5, 14);
    fb_fill_rect(fb, 480, 395, 140, 70, 4);
    fb_rect(fb, 480, 395, 140, 70, 15);
    for (int16_t i = 0; i < 8; i++)
        fb_line(fb, 490, 455, (int16_t)(500 + i * 16), 405, (uint8_t)(i + 8));
}
