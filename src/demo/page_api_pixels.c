// API reference, pixels: clear, one pixel, many pixels of one color, many
// pixels each with its color. A ring marks each pixel, which alone is hard
// to see.
#include "api_doc.h"
#include "fortuna_client.h"
#include "gfx.h"
#include "pages.h"

#include <stdio.h>

static void ring(Framebuffer *fb, int ox, int oy, int x, int y)
{
    fb_circle(fb, (int16_t)(ox + x), (int16_t)(oy + y), 5, C_BLUE);
}

static void clear_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const uint8_t color = C_BLUE;
    ex->len = fc_clear(ex->bytes, sizeof ex->bytes, color);
    snprintf(ex->call, sizeof ex->call, "fc_clear(b,n, %d)", color);
    ex->color = color;
    fb_fill_rect(fb, (int16_t)(ox + 1), (int16_t)(oy + 1), API_BOX_W - 1, API_BOX_H - 1, color);
    api_mark_label(fb, ox, oy, API_BOX_W / 2, API_BOX_H / 2, "the whole screen", API_LABEL_BELOW);
}

static void pixel_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 72, y = 60;
    const uint8_t color = C_YELLOW;
    ex->len = fc_pixel(ex->bytes, sizeof ex->bytes, x, y, color);
    snprintf(ex->call, sizeof ex->call, "fc_pixel(b,n, %d,%d, %d)", x, y, color);
    ex->color = color;
    fb_set_pixel(fb, (int16_t)(ox + x), (int16_t)(oy + y), color);
    ring(fb, ox, oy, x, y);
    api_label(fb, ox, oy, x - 24, y + 9, "(72,60)");
    // The same pixel, 8 times bigger, among its neighbors.
    const int zx = 176, zy = 20, z = 10;
    for (int i = 0; i <= 8; i++) {
        fb_line(fb, (int16_t)(ox + zx + i * z), (int16_t)(oy + zy), (int16_t)(ox + zx + i * z),
                (int16_t)(oy + zy + 8 * z), C_BLUE);
        fb_hline(fb, (int16_t)(ox + zx), (int16_t)(oy + zy + i * z), 8 * z + 1, C_BLUE);
    }
    fb_fill_rect(fb, (int16_t)(ox + zx + 4 * z + 1), (int16_t)(oy + zy + 4 * z + 1), z - 1, z - 1,
                 color);
    fb_line(fb, (int16_t)(ox + x + 5), (int16_t)(oy + y - 3), (int16_t)(ox + zx - 2),
            (int16_t)(oy + zy + 4 * z + 4), C_BLUE);
}

static void pixels_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    // The Big Dipper.
    static const FcPoint stars[] = {
        { 30, 40 }, { 76, 34 }, { 112, 46 }, { 150, 62 }, { 160, 98 }, { 224, 104 },
    };
    const uint16_t count = sizeof stars / sizeof stars[0];
    const uint8_t color = C_WHITE;
    ex->len = fc_pixels(ex->bytes, sizeof ex->bytes, stars, count, color);
    snprintf(ex->call, sizeof ex->call, "fc_pixels(b,n, stars, %u, %d)", count, color);
    ex->color = color;
    for (int i = 0; i < count; i++) {
        fb_set_pixel(fb, (int16_t)(ox + stars[i].x), (int16_t)(oy + stars[i].y), color);
        ring(fb, ox, oy, stars[i].x, stars[i].y);
        char label[4];
        snprintf(label, sizeof label, "%d", i);
        api_label(fb, ox, oy, stars[i].x - 3, stars[i].y - 22, label);
    }
}

static void colored_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    static const FcPixel dots[] = {
        { 40, 60, C_RED }, { 90, 60, C_ORANGE }, { 140, 60, C_YELLOW },
        { 190, 60, C_LIME }, { 240, 60, C_SKY },
    };
    const uint16_t count = sizeof dots / sizeof dots[0];
    ex->len = fc_pixels_colored(ex->bytes, sizeof ex->bytes, dots, count);
    snprintf(ex->call, sizeof ex->call, "fc_pixels_colored(b,n, dots, %u)", count);
    ex->color = C_RED;
    for (int i = 0; i < count; i++) {
        fb_set_pixel(fb, (int16_t)(ox + dots[i].x), (int16_t)(oy + dots[i].y), dots[i].color);
        fb_circle(fb, (int16_t)(ox + dots[i].x), (int16_t)(oy + dots[i].y), 5, dots[i].color);
        char label[8];
        snprintf(label, sizeof label, "c=%d", dots[i].color);
        api_label(fb, ox, oy, dots[i].x - 14, dots[i].y + 9, label);
    }
}

static const ApiEntry entries[] = {
    { 0x20, "Clear", "the whole screen", clear_example },
    { 0x21, "Pixel", "x, y, color", pixel_example },
    { 0x22, "Pixels", "one color, x and y each", pixels_example },
    { 0x23, "Colored pixels", "a color each", colored_example },
};

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    if (full)
        api_draw_page(fb, "PIXELS", entries, (int)(sizeof entries / sizeof entries[0]));
}

const DemoPage page_api_pixels = { "API: pixels", FB_RES_640X480, false, draw, nullptr };
