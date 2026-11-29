// API reference, uploads: image and font upload, and deleting them. The
// files are real: the heart sprite as FVB, the A-B-C font as FVF
// (api_art.c), built here the way fvb-convert and fvf-convert write them.
#include "api_art.h"
#include "api_doc.h"
#include "fortuna_client.h"
#include "gfx.h"
#include "pages.h"

#include <stdio.h>

enum { IMAGE_SLOT = 5, FONT_SLOT = 8 };

// A row of slots from `first`: filled ones in `fill`, `crossed` struck out
// (-1 for none), with a label under each.
static void slot_row(Framebuffer *fb, int ox, int oy, int y, int first, int count,
                     unsigned filled, int crossed, uint8_t fill)
{
    const int w = 30, step = 34;
    for (int i = 0; i < count; i++) {
        int x = ox + 8 + i * step;
        int slot = first + i;
        if (filled & (1u << i))
            fb_fill_rect(fb, (int16_t)x, (int16_t)(oy + y), w, 20, fill);
        fb_rect(fb, (int16_t)x, (int16_t)(oy + y), w, 20, C_SKY);
        if (slot == crossed) {
            fb_line(fb, (int16_t)x, (int16_t)(oy + y), (int16_t)(x + w - 1),
                    (int16_t)(oy + y + 19), C_RED);
            fb_line(fb, (int16_t)x, (int16_t)(oy + y + 19), (int16_t)(x + w - 1),
                    (int16_t)(oy + y), C_RED);
        }
        char label[8];
        snprintf(label, sizeof label, "%d", slot);
        api_label(fb, ox, oy, 8 + i * step + 9, y + 23, label);
    }
}

static void upload_image_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    uint8_t fvb[64];
    size_t size = sprite_fvb(&art_heart, fvb, sizeof fvb);
    ex->len = fc_upload_image(ex->bytes, sizeof ex->bytes, IMAGE_SLOT, fvb, (uint32_t)size);
    snprintf(ex->call, sizeof ex->call, "fc_upload_image(b,n, %d, fvb, %zu)", IMAGE_SLOT, size);
    ex->color = C_RED;
    sprite_draw(fb, ox + 16, oy + 12, &art_heart, 8, false, false, 0);
    api_label(fb, ox, oy, 96, 12, "8x8 heart, from fvb-convert");
    char line[40];
    snprintf(line, sizeof line, "%zu bytes: header + 32", size);
    api_label(fb, ox, oy, 96, 30, line);
    api_label(fb, ox, oy, 96, 48, "into slot 5 (of 0-1023)");
    api_label(fb, ox, oy, 96, 66, "draw it with fc_image");
}

static void upload_font_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    uint8_t fvf[64];
    size_t size = art_tiny_fvf(fvf, sizeof fvf);
    ex->len = fc_upload_font(ex->bytes, sizeof ex->bytes, FONT_SLOT, fvf, (uint32_t)size);
    snprintf(ex->call, sizeof ex->call, "fc_upload_font(b,n, %d, fvf, %zu)", FONT_SLOT, size);
    ex->color = C_WHITE;
    // The sheet, big, then text in the font.
    const Font *f = art_tiny_font();
    for (int i = 0; i < 3; i++)
        gfx_big_char(fb, ox + 12 + i * 36, oy + 12, f, (uint32_t)('A' + i), 6, 6, C_WHITE, -1);
    api_label(fb, ox, oy, 12, 60, "5x7 sheet: A B C");
    font_draw_text(fb, (int16_t)(ox + 12), (int16_t)(oy + 84), f, C_YELLOW, FONT_TRANSPARENT,
                   "ABBA CAB", 8);
    gfx_big_char(fb, ox + 140, oy + 12, f, 'C', 3, 3, C_LIME, -1);
    gfx_big_char(fb, ox + 160, oy + 12, f, 'A', 3, 3, C_LIME, -1);
    gfx_big_char(fb, ox + 180, oy + 12, f, 'B', 3, 3, C_LIME, -1);
    api_label(fb, ox, oy, 140, 40, "then fc_text(...,");
    api_label(fb, ox, oy, 140, 56, "font slot 8, ...)");
    api_label(fb, ox, oy, 100, 84, "slots 8-15; 0-7 built in");
}

static void delete_image_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_delete_image(ex->bytes, sizeof ex->bytes, IMAGE_SLOT);
    snprintf(ex->call, sizeof ex->call, "fc_delete_image(b,n, %d)", IMAGE_SLOT);
    ex->color = C_RED;
    api_label(fb, ox, oy, 8, 8, "image slots");
    slot_row(fb, ox, oy, 28, 0, 8, 0x2B, IMAGE_SLOT, C_GREEN);
    api_label(fb, ox, oy, 8, 80, "its memory is free again;");
    api_label(fb, ox, oy, 8, 96, "upload into a slot only when empty");
}

static void delete_font_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_delete_font(ex->bytes, sizeof ex->bytes, FONT_SLOT);
    snprintf(ex->call, sizeof ex->call, "fc_delete_font(b,n, %d)", FONT_SLOT);
    ex->color = C_WHITE;
    api_label(fb, ox, oy, 8, 8, "font slots 4-11");
    slot_row(fb, ox, oy, 28, 4, 8, 0x30, FONT_SLOT, C_VIOLET);
    api_label(fb, ox, oy, 8, 80, "0 Fortuna  1 Toshiba  2 VGA  3 IBM:");
    api_label(fb, ox, oy, 8, 96, "built in, never deleted");
}

static const ApiEntry entries[] = {
    { 0x10, "Upload image", "an FVB file", upload_image_example },
    { 0x11, "Upload font", "an FVF file", upload_font_example },
    { 0x12, "Delete image", "frees the slot", delete_image_example },
    { 0x13, "Delete font", "uploaded fonts only", delete_font_example },
};

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    if (full)
        api_draw_page(fb, "UPLOADS", entries, (int)(sizeof entries / sizeof entries[0]));
}

const DemoPage page_api_uploads = { "API: uploads", FB_RES_640X480, false, draw, nullptr };
