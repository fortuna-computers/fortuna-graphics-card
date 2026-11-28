#include "font_commands.h"

#include "bytes.h"
#include "fonts/fonts.h"
#include "fonts/utf8.h"
#include "framebuffer/fps.h"

#include <stdio.h>

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)get_u16(p) | (uint32_t)get_u16(p + 2) << 16;
}

// ---- 0x11 upload, 0x13 delete -------------------------------------------------

void cmd_upload_font(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    fonts_upload_begin(get_u16(&params[0]), get_u32(&params[2]));
}

uint32_t cmd_upload_font_len(const uint8_t *params)
{
    return get_u32(&params[2]);
}

void cmd_upload_font_data(Framebuffer *fb, const uint8_t *data, size_t n)
{
    (void)fb;
    fonts_upload_data(data, n);
}

void cmd_upload_font_end(Framebuffer *fb)
{
    (void)fb;
    fonts_upload_end();
}

void cmd_delete_font(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    fonts_delete(get_u16(params));
}

// ---- 0x28 text ----------------------------------------------------------------

// The text being received: where its next character goes. x is an int: a
// long line runs past the int16 range, and those characters are off-screen.
static struct {
    const Font *font;   // null: empty slot, the text is read and dropped
    int x;
    int16_t y;
    uint8_t fg, bg;
    Utf8Decoder decoder;
} text;

static void draw(Framebuffer *fb, uint32_t code_point)
{
    if (text.x <= INT16_MAX)
        font_draw_char(fb, (int16_t)text.x, text.y, text.font, code_point, text.fg, text.bg);
    text.x += text.font->width;
}

void cmd_text(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t slot = get_u16(&params[4]);
    uint8_t bg = params[7];
    text = (typeof(text)){
        .font = fonts_get(slot),
        .x = get_i16(&params[0]),
        .y = get_i16(&params[2]),
        .fg = params[6],
        // 255 is transparent at every pixel format; other values are colors.
        .bg = bg == 255 ? FONT_TRANSPARENT : bg & 0x0F,
    };
    if (text.font == nullptr)
        fprintf(stderr, "comm: text with font slot %u, which is empty; not drawn\n", slot);
}

uint32_t cmd_text_len(const uint8_t *params)
{
    return get_u16(&params[8]);
}

void cmd_text_data(Framebuffer *fb, const uint8_t *data, size_t n)
{
    if (text.font == nullptr)
        return;
    uint32_t cps[2];
    for (size_t i = 0; i < n; i++) {
        int count = utf8_feed(&text.decoder, data[i], cps);
        for (int k = 0; k < count; k++)
            draw(fb, cps[k]);
    }
}

void cmd_text_end(Framebuffer *fb)
{
    uint32_t cp;
    if (utf8_finish(&text.decoder, &cp) && text.font != nullptr)
        draw(fb, cp);
}

// ---- 0x2D show FPS ------------------------------------------------------------

// Any nonzero byte turns the overlay on.
void cmd_show_fps(Framebuffer *fb, const uint8_t *params)
{
    fb_fps_show(fb, params[0] != 0);
}
