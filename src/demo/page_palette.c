// Color 1: the 16 colors with their names and RGB values, the 120 two-color
// mixes a checkerboard gives, and gradients made with ordered dithering.
// 640x480, one buffer, drawn once.
#include "framebuffer/palette.h"
#include "gfx.h"
#include "pages.h"

#include <stdio.h>

static const char *const names[16] = {
    "black", "navy", "dark green", "blue", "green", "sky", "lime", "cyan",
    "red", "magenta", "dark orange", "violet", "orange", "pink", "yellow", "white",
};

static const uint8_t bayer4[4][4] = {
    { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 },
};

static void draw_swatches(Framebuffer *fb)
{
    const Font *ibm = gfx_ibm();
    const Font *small = gfx_fortuna();
    for (int i = 0; i < 16; i++) {
        int x = 16 + (i % 4) * 154, y = 50 + (i / 4) * 46;
        fb_fill_rect(fb, (int16_t)x, (int16_t)y, 32, 38, (uint8_t)i);
        if (i == C_BLACK)
            fb_rect(fb, (int16_t)x, (int16_t)y, 32, 38, C_BLUE);
        char text[24];
        snprintf(text, sizeof text, "%d %s", i, names[i]);
        gfx_text(fb, x + 38, y + 4, ibm, C_WHITE, text);
        snprintf(text, sizeof text, "#%06X", (unsigned)fb_palette[i]);
        gfx_text(fb, x + 38, y + 21, small, C_SKY, text);
    }
}

// Every pair of colors as a checkerboard: the cell for (row, column) mixes
// the two.
static void draw_mixes(Framebuffer *fb, int x0, int y0)
{
    const int cell = 12;
    const Font *small = gfx_fortuna();
    gfx_text(fb, x0 - 14, y0 - 30, small, C_WHITE, "Checkerboard mixes");
    static const char hex[] = "0123456789ABCDEF";
    for (int i = 0; i < 16; i++) {
        char label[2] = { hex[i], '\0' };
        gfx_text(fb, x0 + i * cell + 3, y0 - 15, small, C_BLUE, label);
        gfx_text(fb, x0 - 10, y0 + i * cell - 1, small, C_BLUE, label);
    }
    for (int a = 0; a < 16; a++)
        for (int b = 0; b < 16; b++)
            for (int y = 0; y < cell; y++)
                for (int x = 0; x < cell; x++)
                    fb_set_pixel(fb, (int16_t)(x0 + b * cell + x), (int16_t)(y0 + a * cell + y),
                                 (uint8_t)((x + y) % 2 ? a : b));
}

// A ramp of colors, blended between neighbors with 4x4 Bayer dithering.
static void draw_gradient(Framebuffer *fb, int x0, int y0, int w, int h, const uint8_t *ramp,
                          int n, const char *label)
{
    gfx_text(fb, x0, y0, gfx_fortuna(), C_WHITE, label);
    y0 += 16;
    for (int x = 0; x < w; x++) {
        int pos = x * (n - 1) * 16 / w;   // 1/16 steps along the ramp
        int seg = pos / 16, frac = pos % 16;
        for (int y = 0; y < h; y++) {
            uint8_t c = frac > bayer4[y % 4][x % 4] ? ramp[seg + 1] : ramp[seg];
            fb_set_pixel(fb, (int16_t)(x0 + x), (int16_t)(y0 + y), c);
        }
    }
}

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    if (!full)
        return;
    fb_clear(fb, C_BLACK);
    gfx_page_title(fb, "16 COLORS", "4 bits per pixel, two pixels per byte",
                   "and many more where two of them are mixed");
    draw_swatches(fb);
    draw_mixes(fb, 40, 264);

    static const uint8_t gray[] = { C_BLACK, C_NAVY, C_BLUE, C_SKY, C_CYAN, C_WHITE };
    static const uint8_t fire[] = { C_BLACK, C_RED, C_DARK_ORANGE, C_ORANGE, C_YELLOW, C_WHITE };
    static const uint8_t forest[] = { C_BLACK, C_DARK_GREEN, C_GREEN, C_LIME, C_YELLOW };
    static const uint8_t dusk[] = { C_NAVY, C_VIOLET, C_MAGENTA, C_PINK, C_ORANGE, C_YELLOW };
    const int x = 256, w = 368;
    draw_gradient(fb, x, 234, w, 24, gray, 6, "Gradients, 4x4 Bayer dithering: ocean");
    draw_gradient(fb, x, 288, w, 24, fire, 6, "fire");
    draw_gradient(fb, x, 342, w, 24, forest, 5, "forest");
    draw_gradient(fb, x, 396, w, 24, dusk, 6, "dusk");
}

const DemoPage page_palette = { "16 colors", FB_RES_640X480, false, draw, nullptr };
