#include "palette.h"

#include "corner_dots.h"
#include "box_overlay.h"
#include "band.h"
#include "fps.h"

#include <string.h>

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

static uint8_t *row_to_rgb(const uint8_t *row, int width, uint8_t *out, int channels)
{
    for (int x = 0; x < width; x++) {
        uint8_t byte = row[x / 2];
        uint32_t color = fb_palette[x % 2 == 0 ? byte >> 4 : byte & 0x0F];
        *out++ = (uint8_t)(color >> 16);
        *out++ = (uint8_t)(color >> 8);
        *out++ = (uint8_t)color;
        if (channels == 4)
            *out++ = 0xFF;
    }
    return out;
}

static void pixels_to_rgb(const Framebuffer *fb, const uint8_t *pixels, uint8_t *out, int channels)
{
    for (int y = 0; y < fb->height; y++)
        out = row_to_rgb(&pixels[y * fb->stride], fb->width, out, channels);
}

void fb_to_rgb(const Framebuffer *fb, uint8_t *out, int channels)
{
    pixels_to_rgb(fb, fb->pixels, out, channels);
}

void fb_shown_to_rgb(const Framebuffer *fb, uint8_t *out, int channels)
{
    pixels_to_rgb(fb, fb_shown(fb), out, channels);
}

void fb_screen_to_rgb(const Framebuffer *fb, FbPointerFrame pointer, uint8_t *out, int channels)
{
    const uint8_t *pixels = fb_shown(fb);
    FbBandFrame band = fb_band_frame(fb);
    uint8_t row[FB_MAX_STRIDE];
    for (int y = 0; y < fb->height; y++) {
        const uint8_t *src = &pixels[y * fb->stride];
        if (fb_band_on_row(band, y) || fb_pointer_on_row(pointer, y) || fb_fps_on_row(fb, y) || fb_corner_dots_on_row(fb, y)
            || fb_box_on_row(fb, y)) {
            memcpy(row, src, (size_t)fb->stride);
            fb_band_overlay_row(fb, band, y, row);
            fb_box_overlay_row(fb, y, row);
            fb_fps_overlay_row(fb, y, row);
            fb_pointer_overlay_row(fb, pointer, y, row);
            fb_corner_dots_overlay_row(fb, y, row);
            src = row;
        }
        out = row_to_rgb(src, fb->width, out, channels);
    }
}
