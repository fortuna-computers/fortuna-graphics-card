// API reference, uploads: image and font upload and delete. The files are
// real: the heart sprite as FVB, the A-B-C font as FVF (api_art.c), built
// the way fvb-convert and fvf-convert write them.
#include "api_art.h"
#include "api_doc.h"
#include "api_funcs.h"
#include "fortuna_client.h"
#include "gfx.h"

#include <stdio.h>

enum { IMAGE_SLOT = 5, FONT_SLOT = 8 };

static void upload_image_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    uint8_t fvb[64];
    size_t size = sprite_fvb(&art_heart, fvb, sizeof fvb);
    ex->len = fc_upload_image(ex->bytes, sizeof ex->bytes, IMAGE_SLOT, fvb, (uint32_t)size);
    snprintf(ex->call, sizeof ex->call, "fc_upload_image(buf, max, %d, heart_fvb, %zu);",
             IMAGE_SLOT, size);
    api_field(ex, "upload", 1);
    api_field(ex, "slot", 2);
    api_field(ex, "size", 4);
    api_field(ex, "FVB header", 9);
    api_field(ex, "pixels, 8 rows of 4 bytes", (int)size - 9);
    sprite_draw(fb, ox + 16, oy + 12, &art_heart, 8, false, false, 0);
    api_label(fb, ox, oy, 96, 12, "8x8, made with");
    api_label(fb, ox, oy, 96, 28, "fvb-convert");
    api_label(fb, ox, oy, 96, 52, "then: fc_image(buf, max,");
    api_label(fb, ox, oy, 96, 68, "x, y, 5)");
}

const ApiFunc api_fc_upload_image = {
    "fc_upload_image", 0x10, "Upload image",
    "int fc_upload_image(uint8_t *buf, size_t max, uint16_t slot, const uint8_t *fvb, "
    "uint32_t size);",
    { "Stores an FVB file (from fvb-convert: PNG, JPG or BMP in) in an",
      "image slot, for fc_image. A slot in use, a bad file or one that",
      "doesn't fit is rejected: the slot stays as it was." },
    { { "slot", "0-1023, empty" }, { "fvb, size", "the file's bytes" } },
    upload_image_example, true, false, nullptr,
};

static void upload_font_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    uint8_t fvf[64];
    size_t size = art_tiny_fvf(fvf, sizeof fvf);
    ex->len = fc_upload_font(ex->bytes, sizeof ex->bytes, FONT_SLOT, fvf, (uint32_t)size);
    snprintf(ex->call, sizeof ex->call, "fc_upload_font(buf, max, %d, abc_fvf, %zu);",
             FONT_SLOT, size);
    api_field(ex, "upload", 1);
    api_field(ex, "slot", 2);
    api_field(ex, "size", 4);
    api_field(ex, "FVF header", 13);
    api_field(ex, "range A-C", 6);
    api_field(ex, "sheet, 7 rows", (int)size - 19);
    const Font *f = art_tiny_font();
    for (int i = 0; i < 3; i++)
        gfx_big_char(fb, ox + 12 + i * 36, oy + 12, f, (uint32_t)('A' + i), 6, 6, C_WHITE, -1);
    api_label(fb, ox, oy, 12, 60, "the sheet: A B C, 5x7");
    gfx_big_char(fb, ox + 140, oy + 12, f, 'C', 3, 3, C_LIME, -1);
    gfx_big_char(fb, ox + 160, oy + 12, f, 'A', 3, 3, C_LIME, -1);
    gfx_big_char(fb, ox + 180, oy + 12, f, 'B', 3, 3, C_LIME, -1);
    api_label(fb, ox, oy, 140, 40, "fc_text in slot 8");
    api_label(fb, ox, oy, 12, 84, "made with fvf-convert");
}

const ApiFunc api_fc_upload_font = {
    "fc_upload_font", 0x11, "Upload font",
    "int fc_upload_font(uint8_t *buf, size_t max, uint16_t slot, const uint8_t *fvf, "
    "uint32_t size);",
    { "Stores an FVF font (from fvf-convert: a PNG character sheet in)",
      "in a font slot, for fc_text. Rejected like an image upload." },
    { { "slot", "8-15, empty (0-7 are built in)" }, { "fvf, size", "the file's bytes" } },
    upload_font_example, true, false, nullptr,
};

static void delete_image_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_delete_image(ex->bytes, sizeof ex->bytes, IMAGE_SLOT);
    snprintf(ex->call, sizeof ex->call, "fc_delete_image(buf, max, %d);", IMAGE_SLOT);
    api_field(ex, "delete", 1);
    api_field(ex, "slot", 2);
}

const ApiFunc api_fc_delete_image = {
    "fc_delete_image", 0x12, "Delete image",
    "int fc_delete_image(uint8_t *buf, size_t max, uint16_t slot);",
    { "Frees an image slot and its memory, ready for a new upload.",
      "A mode switch empties every slot." },
    { { "slot", "0-1023; an empty one stays empty" } },
    delete_image_example, false, false, nullptr,
};

static void delete_font_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_delete_font(ex->bytes, sizeof ex->bytes, FONT_SLOT);
    snprintf(ex->call, sizeof ex->call, "fc_delete_font(buf, max, %d);", FONT_SLOT);
    api_field(ex, "delete", 1);
    api_field(ex, "slot", 2);
}

const ApiFunc api_fc_delete_font = {
    "fc_delete_font", 0x13, "Delete font",
    "int fc_delete_font(uint8_t *buf, size_t max, uint16_t slot);",
    { "Frees an uploaded font's slot. The built-in fonts (0 Fortuna,",
      "1 Toshiba, 2 VGA, 3 IBM, 4 Tiny5) stay." },
    { { "slot", "8-15" } },
    delete_font_example, false, false, nullptr,
};
