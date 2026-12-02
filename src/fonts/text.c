// Text drawing: the part of the fonts module that writes into a framebuffer.
#include "font.h"
#include "utf8.h"

#include "framebuffer/framebuffer.h"

void font_draw_char(Framebuffer *fb, int16_t x, int16_t y, const Font *f, uint32_t code_point,
                    uint8_t fg, uint8_t bg)
{
    // Cells entirely outside the clip's view cost nothing (int arithmetic:
    // no overflow).
    const FbRect *v = &fb->clip.view;
    if (x >= v->right || y >= v->bottom || x + f->width <= v->left || y + f->height <= v->top)
        return;
    const uint8_t *row = font_glyph(f, code_point);
    bool opaque = bg <= 15;
    for (int v = 0; v < f->height; v++, row += f->row_bytes) {
        for (int u = 0; u < f->width; u++) {
            bool ink = row[u / 8] & (0x80 >> (u % 8));
            if (ink || opaque)
                fb_set_pixel(fb, (int16_t)(x + u), (int16_t)(y + v), ink ? fg : bg);
        }
    }
}

int font_draw_text(Framebuffer *fb, int16_t x, int16_t y, const Font *f, uint8_t fg, uint8_t bg,
                   const char *utf8, size_t len)
{
    Utf8Decoder decoder = { 0 };
    int pen = x;
    uint32_t cps[2];
    for (size_t i = 0; i < len; i++) {
        int n = utf8_feed(&decoder, (uint8_t)utf8[i], cps);
        for (int k = 0; k < n; k++, pen += f->width)
            if (pen <= INT16_MAX)
                font_draw_char(fb, (int16_t)pen, y, f, cps[k], fg, bg);
    }
    if (utf8_finish(&decoder, cps)) {
        if (pen <= INT16_MAX)
            font_draw_char(fb, (int16_t)pen, y, f, cps[0], fg, bg);
        pen += f->width;
    }
    return pen;
}
