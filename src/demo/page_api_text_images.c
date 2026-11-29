// API reference, text and images: text, image, advanced image, raw pixels.
// The images are the rocket sprite (api_art.c), as if uploaded to slot 7.
#include "api_art.h"
#include "api_doc.h"
#include "fortuna_client.h"
#include "gfx.h"
#include "pages.h"

#include <stdio.h>
#include <string.h>

enum { SLOT = 7 };

static void text_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 24, y = 36;
    const uint8_t fg = C_YELLOW;
    const char *text = "Hello, wörld!";
    const uint16_t len = (uint16_t)strlen(text);
    ex->len = fc_text(ex->bytes, sizeof ex->bytes, x, y, FC_FONT_VGA, fg, FC_TRANSPARENT, text,
                      len);
    snprintf(ex->call, sizeof ex->call, "fc_text(b,n, %d,%d, %d, %d, 255, s, %u)", x, y,
             FC_FONT_VGA, fg, len);
    ex->color = fg;
    gfx_text(fb, ox + x, oy + y, gfx_vga(), fg, text);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    api_label(fb, ox, oy, x, y + 22, "font 2 = VGA 8x16");
    api_label(fb, ox, oy, x, y + 38, "bg 255 = transparent");
    api_label(fb, ox, oy, x, y + 54, "s: UTF-8, len in bytes");
}

static void image_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 40, y = 40;
    ex->len = fc_image(ex->bytes, sizeof ex->bytes, x, y, SLOT);
    snprintf(ex->call, sizeof ex->call, "fc_image(b,n, %d,%d, %d)", x, y, SLOT);
    ex->color = C_WHITE;
    sprite_draw(fb, ox + x, oy + y, &art_rocket, 1, false, false, 0);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    // Four times as big, to show the pixels.
    sprite_draw(fb, ox + 150, oy + 24, &art_rocket, 4, false, false, 0);
    api_label(fb, ox, oy, 120, 92, "slot 7, 16x16, 4x here");
}

static void advanced_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 150, y = 30;
    const FcImageOptions opt = { .flip_h = false, .flip_v = true, .rotation = FC_ROTATE_90 };
    ex->len = fc_image_advanced(ex->bytes, sizeof ex->bytes, x, y, SLOT, &opt);
    snprintf(ex->call, sizeof ex->call, "fc_image_advanced(b,n, %d,%d, %d, &o)", x, y, SLOT);
    ex->color = C_WHITE;
    sprite_draw(fb, ox + 30, oy + y, &art_rocket, 3, false, false, 0);
    api_label(fb, ox, oy, 24, y + 52, "slot 7");
    sprite_draw(fb, ox + x, oy + y, &art_rocket, 3, false, true, 1);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    api_label(fb, ox, oy, 108, y + 52, "o: flip_v, ROTATE_90");
    api_label(fb, ox, oy, 108, y + 68, "3x here");
    fb_line(fb, (int16_t)(ox + 88), (int16_t)(oy + 54), (int16_t)(ox + 138), (int16_t)(oy + 54),
            C_WHITE);
    fb_line(fb, (int16_t)(ox + 134), (int16_t)(oy + 50), (int16_t)(ox + 138), (int16_t)(oy + 54),
            C_WHITE);
    fb_line(fb, (int16_t)(ox + 134), (int16_t)(oy + 58), (int16_t)(ox + 138), (int16_t)(oy + 54),
            C_WHITE);
}

static void raw_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 32, y = 40;
    enum { W = 8, H = 4 };
    // A rainbow, two pixels per byte, first in the high nibble.
    static const uint8_t px[W / 2 * H] = {
        0x8A, 0xCE, 0x64, 0x75,
        0x8A, 0xCE, 0x64, 0x75,
        0x9B, 0xD9, 0x31, 0x37,
        0x9B, 0xD9, 0x31, 0x37,
    };
    ex->len = fc_raw_pixels(ex->bytes, sizeof ex->bytes, x, y, W, H, px);
    snprintf(ex->call, sizeof ex->call, "fc_raw_pixels(b,n, %d,%d, %d,%d, px)", x, y, W, H);
    ex->color = C_RED;
    for (int r = 0; r < H; r++)
        fb_draw_packed(fb, (int16_t)(ox + x), (int16_t)(oy + y + r), px + r * W / 2, 0, W, 255);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    // Zoomed, with the bytes of the first row.
    const int z = 12, zx = 120, zy = 26;
    for (int r = 0; r < H; r++)
        for (int c = 0; c < W; c++) {
            uint8_t b = px[r * W / 2 + c / 2];
            uint8_t color = c % 2 ? b & 0x0F : b >> 4;
            fb_fill_rect(fb, (int16_t)(ox + zx + c * z), (int16_t)(oy + zy + r * z), z - 1, z - 1,
                         color);
        }
    api_label(fb, ox, oy, zx, zy + H * z + 6, "row 0: 8A CE 64 75");
    api_label(fb, ox, oy, zx, zy + H * z + 22, "2 pixels per byte");
}

static const ApiEntry entries[] = {
    { 0x28, "Text", "UTF-8, any font slot", text_example },
    { 0x29, "Image", "a slot, top-left at x, y", image_example },
    { 0x2A, "Advanced image", "flip, turn, cut", advanced_example },
    { 0x2B, "Raw pixels", "no slot needed", raw_example },
};

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    if (full)
        api_draw_page(fb, "TEXT & IMAGES", entries, (int)(sizeof entries / sizeof entries[0]));
}

const DemoPage page_api_text_images = { "API: text & images", FB_RES_640X480, false, draw,
                                        nullptr };
