#include "skeleton.h"

void skeleton_draw(Framebuffer *fb)
{
    int bar_width = fb->width / 16;
    for (int y = 0; y < fb->height / 2; y++)
        for (int x = 0; x < bar_width * 16; x++)
            fb_set_pixel(fb, x, y, (uint8_t)(x / bar_width));

    for (int x = 0; x < fb->width; x++) {
        fb_set_pixel(fb, x, 0, 15);
        fb_set_pixel(fb, x, fb->height - 1, 15);
    }
    for (int y = 0; y < fb->height; y++) {
        fb_set_pixel(fb, 0, y, 15);
        fb_set_pixel(fb, fb->width - 1, y, 15);
    }

    for (int y = fb->height / 2; y < fb->height; y++)
        fb_set_pixel(fb, y - fb->height / 2, y, 14);
}
