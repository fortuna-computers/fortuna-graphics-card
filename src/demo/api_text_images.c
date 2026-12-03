// API reference, text and images (0x28-0x2B). The images are the rocket
// sprite (api_art.c), as if uploaded to slot 7.
#include "api_art.h"
#include "api_doc.h"
#include "api_funcs.h"
#include "fortuna_client.h"
#include "gfx.h"

#include <stdio.h>
#include <string.h>

enum { SLOT = 7 };

static void xy_fields(ApiExample *ex)
{
    api_field(ex, "x", 2);
    api_field(ex, "y", 2);
}

// ---- Text ---------------------------------------------------------------------

static void text_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 24, y = 36;
    const uint8_t fg = C_YELLOW;
    const char *text = "Hello, wörld!";
    const uint16_t len = (uint16_t)strlen(text);
    ex->len = fc_text(ex->bytes, sizeof ex->bytes, x, y, FC_FONT_VGA, fg, FC_TRANSPARENT, text,
                      len);
    snprintf(ex->call, sizeof ex->call, "fc_text(buf, max, %d, %d, %d, %d, %d, \"%s\", %u);",
             x, y, FC_FONT_VGA, fg, FC_TRANSPARENT, text, len);
    api_field(ex, "text", 1);
    xy_fields(ex);
    api_field(ex, "font", 2);
    api_field(ex, "fg", 1);
    api_field(ex, "bg", 1);
    api_field(ex, "length", 2);
    api_field(ex, "UTF-8 text (ö is 2 bytes)", len);
    gfx_text(fb, ox + x, oy + y, gfx_vga(), fg, text);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    api_label(fb, ox, oy, x, y + 26, "font 2: VGA 8x16");
    api_label(fb, ox, oy, x, y + 42, "bg 255: transparent");
}

const ApiFunc api_fc_text = {
    "fc_text", 0x28, "Text",
    "int fc_text(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t font_slot, "
    "uint8_t fg, uint8_t bg, const char *utf8, uint16_t len);",
    { "One line of UTF-8 text (no wrapping) in a font slot: 0 Fortuna",
      "7x14, 1 Toshiba 8x15, 2 VGA 8x16, 3 IBM 8x16, 4 Tiny5 6x9,",
      "8-15 uploaded.",
      "Characters the font lacks draw as its replacement, e.g. '?'." },
    { { "x, y", "top-left of the first character" }, { "font_slot", "0-15" },
      { "fg", "ink color" }, { "bg", "cell color, or 255 (FC_TRANSPARENT)" },
      { "utf8, len", "the text and its length in bytes" } },
    text_example, true, false, nullptr,
};

// ---- Image --------------------------------------------------------------------

static void image_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 40, y = 40;
    ex->len = fc_image(ex->bytes, sizeof ex->bytes, x, y, SLOT);
    snprintf(ex->call, sizeof ex->call, "fc_image(buf, max, %d, %d, %d);", x, y, SLOT);
    api_field(ex, "image", 1);
    xy_fields(ex);
    api_field(ex, "slot", 2);
    sprite_draw(fb, ox + x, oy + y, &art_rocket, 1, false, false, 0);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    sprite_draw(fb, ox + 150, oy + 24, &art_rocket, 4, false, false, 0);
    api_label(fb, ox, oy, 120, 92, "slot 7, 16x16, 4x here");
}

const ApiFunc api_fc_image = {
    "fc_image", 0x29, "Image",
    "int fc_image(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t slot);",
    { "Draws an uploaded image (see fc_upload_image) with its top-left",
      "corner at (x, y). Its transparent color is skipped; an empty",
      "slot draws nothing." },
    { { "x, y", "top-left corner" }, { "slot", "image slot 0-1023" } },
    image_example, true, false, nullptr,
};

// ---- Advanced image -----------------------------------------------------------

static void arrow(Framebuffer *fb, int x0, int x1, int y)
{
    fb_hline(fb, (int16_t)x0, (int16_t)y, (int16_t)(x1 - x0 + 1), C_WHITE);
    fb_line(fb, (int16_t)(x1 - 4), (int16_t)(y - 4), (int16_t)x1, (int16_t)y, C_WHITE);
    fb_line(fb, (int16_t)(x1 - 4), (int16_t)(y + 4), (int16_t)x1, (int16_t)y, C_WHITE);
}

static void advanced_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 150, y = 30;
    const FcImageOptions opt = { .flip_v = true, .rotation = FC_ROTATE_90 };
    ex->len = fc_image_advanced(ex->bytes, sizeof ex->bytes, x, y, SLOT, &opt);
    snprintf(ex->call, sizeof ex->call,
             "FcImageOptions o = { .flip_v = true, .rotation = FC_ROTATE_90 }; "
             "fc_image_advanced(buf, max, %d, %d, %d, &o);", x, y, SLOT);
    api_field(ex, "adv.", 1);
    xy_fields(ex);
    api_field(ex, "slot", 2);
    api_field(ex, "options: v-flip, 90\u00B0", 1);
    sprite_draw(fb, ox + 30, oy + y, &art_rocket, 3, false, false, 0);
    api_label(fb, ox, oy, 24, y + 52, "slot 7");
    sprite_draw(fb, ox + x, oy + y, &art_rocket, 3, false, true, 1);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    api_label(fb, ox, oy, 120, y + 52, "flipped, turned");
    api_label(fb, ox, oy, 120, y + 68, "(3x here)");
    arrow(fb, ox + 88, ox + 138, oy + 54);
}

const ApiFunc api_fc_image_advanced = {
    "fc_image_advanced", 0x2A, "Advanced image",
    "int fc_image_advanced(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t slot, "
    "const FcImageOptions *opt);",
    { "An image cut, flipped and turned: the region (if set) is cut",
      "first, then flipped, then turned clockwise. 8 bytes, 16 with",
      "a region (options bit 4, then its x, y, width, height)." },
    { { "x, y", "top-left of the result" }, { "slot", "image slot" },
      { "opt", "flip_h, flip_v, rotation (FC_ROTATE_0/90/180/270), region, rx, ry, rw, rh" } },
    advanced_example, true, false, nullptr,
};

// ---- Raw pixels ---------------------------------------------------------------

static void raw_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 32, y = 40;
    enum { W = 8, H = 4 };
    // A rainbow, two pixels per byte, first in the high nibble.
    static const uint8_t px[W / 2 * H] = {
        0x8A, 0xCE, 0x64, 0x75, 0x8A, 0xCE, 0x64, 0x75,
        0x9B, 0xD9, 0x31, 0x37, 0x9B, 0xD9, 0x31, 0x37,
    };
    ex->len = fc_raw_pixels(ex->bytes, sizeof ex->bytes, x, y, W, H, px);
    snprintf(ex->call, sizeof ex->call, "fc_raw_pixels(buf, max, %d, %d, %d, %d, px);", x, y, W,
             H);
    api_field(ex, "raw", 1);
    xy_fields(ex);
    api_field(ex, "width", 2);
    api_field(ex, "height", 2);
    api_field(ex, "row 0", 4);
    api_field(ex, "row 1", 4);
    api_field(ex, "row 2", 4);
    api_field(ex, "row 3", 4);
    for (int r = 0; r < H; r++)
        fb_draw_packed(fb, (int16_t)(ox + x), (int16_t)(oy + y + r), px + r * W / 2, 0, W, 255);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    // Zoomed.
    const int z = 12, zx = 120, zy = 26;
    for (int r = 0; r < H; r++)
        for (int c = 0; c < W; c++) {
            uint8_t b = px[r * W / 2 + c / 2];
            fb_fill_rect(fb, (int16_t)(ox + zx + c * z), (int16_t)(oy + zy + r * z), z - 1, z - 1,
                         c % 2 ? b & 0x0F : b >> 4);
        }
    api_label(fb, ox, oy, zx, zy + H * z + 6, "8A: red, dark orange");
    api_label(fb, ox, oy, zx, zy + H * z + 22, "(12x here)");
}

const ApiFunc api_fc_raw_pixels = {
    "fc_raw_pixels", 0x2B, "Raw pixels",
    "int fc_raw_pixels(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t width, "
    "uint16_t height, const uint8_t *pixels);",
    { "A block of pixels straight into the screen, no slot needed, no",
      "transparency. Two pixels per byte, the first in the high 4 bits;",
      "each row starts on a new byte." },
    { { "x, y", "top-left corner" }, { "width, height", "in pixels" },
      { "pixels", "(width + 1) / 2 * height bytes" } },
    raw_example, true, false, nullptr,
};
