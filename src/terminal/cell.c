#include "cell.h"

// Glyph rows are handled as 32-bit masks, bit 31 = the cell's leftmost
// pixel; wider fonts are cut at 32 pixels.
enum { MAX_CELL_WIDTH = 32 };

static uint32_t glyph_row(const Font *font, const uint8_t *glyph, int row)
{
    if (glyph == nullptr || row < 0)
        return 0;
    const uint8_t *bytes = &glyph[row * font->row_bytes];
    uint32_t bits = 0;
    for (int b = 0; b < font->row_bytes && b < 4; b++)
        bits |= (uint32_t)bytes[b] << (24 - 8 * b);
    return bits;
}

static int italic_shift(TerminalItalic style, int row, int height)
{
    switch (style) {
    case TERMINAL_ITALIC_HALVES:
        return row < height / 2 ? 1 : 0;
    case TERMINAL_ITALIC_THIRDS:
        return row < height / 3 ? 2 : row < height * 2 / 3 ? 1 : 0;
    case TERMINAL_ITALIC_OFF:
        break;
    }
    return 0;
}

static uint32_t ink_row(const Font *font, const uint8_t *glyph, int row, const CellLook *look,
                        TerminalBold bold_style, TerminalItalic italic_style)
{
    uint32_t ink = glyph_row(font, glyph, row);
    if (look->bold) {
        if (bold_style == TERMINAL_BOLD_SHIFT)
            ink |= ink >> 1;
        else if (bold_style == TERMINAL_BOLD_SHIFT_DOWN)
            ink |= glyph_row(font, glyph, row - 1) >> 1;
    }
    if (look->italic)
        ink >>= italic_shift(italic_style, row, font->height);
    if (look->underline && row == font->height - 2)
        ink = ~0u;
    if (look->strike && row == font->height / 2)
        ink = ~0u;
    return ink;
}

void cell_draw(Framebuffer *fb, int x, int y, const Font *font, const uint8_t *glyph,
               const CellLook *look, TerminalBold bold_style, TerminalItalic italic_style)
{
    int width = font->width < MAX_CELL_WIDTH ? font->width : MAX_CELL_WIDTH;
    for (int row = 0; row < font->height; row++) {
        uint32_t ink = ink_row(font, glyph, row, look, bold_style, italic_style);
        for (int u = 0; u < width; u++) {
            bool on = ink & (0x80000000u >> u);
            fb_set_pixel(fb, (int16_t)(x + u), (int16_t)(y + row), on ? look->fg : look->bg);
        }
    }
}

void cell_draw_bar(Framebuffer *fb, int x, int y, const Font *font, uint8_t color)
{
    for (int row = 0; row < font->height; row++) {
        fb_set_pixel(fb, (int16_t)x, (int16_t)(y + row), color);
        fb_set_pixel(fb, (int16_t)(x + 1), (int16_t)(y + row), color);
    }
}

void cell_draw_underline(Framebuffer *fb, int x, int y, const Font *font, uint8_t color)
{
    fb_hline(fb, (int16_t)x, (int16_t)(y + font->height - 2), font->width, color);
    fb_hline(fb, (int16_t)x, (int16_t)(y + font->height - 1), font->width, color);
}
