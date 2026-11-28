#include "palette.h"

const uint32_t fb_palette[16] = {
    0x000000, // 0  black
    0x0000C2, // 1  navy blue
    0x003D00, // 2  dark green
    0x003DC2, // 3  blue
    0x009D00, // 4  green
    0x009DC2, // 5  sky blue
    0x00DA00, // 6  lime
    0x00DAC2, // 7  cyan
    0xFF0000, // 8  red
    0xFF00C2, // 9  magenta
    0xFF3D00, // 10 dark orange
    0xFF3DC2, // 11 violet
    0xFF9D00, // 12 orange
    0xFF9DC2, // 13 pink
    0xFFEA40, // 14 yellow (tuned to the monitor; DAC math gives 0xFFDA00)
    0xFAFAFA, // 15 white, porcelain (tuned to the monitor; DAC math gives 0xFFDAC2)
};

void fb_to_rgb(const Framebuffer *fb, uint8_t *out, int channels)
{
    for (int y = 0; y < fb->height; y++)
        for (int x = 0; x < fb->width; x++) {
            uint32_t color = fb_palette[fb_get_pixel(fb, (int16_t)x, (int16_t)y)];
            *out++ = (uint8_t)(color >> 16);
            *out++ = (uint8_t)(color >> 8);
            *out++ = (uint8_t)color;
            if (channels == 4)
                *out++ = 0xFF;
        }
}
