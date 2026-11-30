// Color 2: text. The four built-in fonts, all 256 characters of the VGA
// font (code page 437), a text-mode window with colored backgrounds, text
// placed to the pixel, and a marquee. The page types itself out, a few
// characters per frame. 640x480, one buffer.
#include "gfx.h"
#include "pages.h"

#include <stdio.h>
#include <string.h>

#include "fonts/builtin.h"

enum {
    MAX_ITEMS = 56,
    MAX_CHARS = 72,
    CHARS_PER_FRAME = 6,
    MARQUEE_Y = 440,
    NO_BG = -1,
};

typedef struct {
    int16_t x, y;
    const Font *f;
    uint8_t fg;
    int8_t bg;          // NO_BG: transparent
    uint8_t adv;        // pixels from one character to the next
    uint8_t len;
    uint16_t text[MAX_CHARS];   // code points, all in the BMP
} Item;

// In the demo's scratch memory (gfx.h), taken again each time the page is
// entered.
static struct {
    Item *items;        // MAX_ITEMS
    int count;
    int item, pos;      // the next character to type
} page;

static const char marquee[] =
    "   ☼  Text goes anywhere, to the pixel, in any of the 16 colors, with or without "
    "a background  ☼  Five fonts built in: Fortuna, IBM, Toshiba, VGA, Tiny5  ☼  Up to "
    "eight more uploaded by the host  ☼  UTF-8 in, code page 437 and more out  ";
static uint32_t marquee_text[sizeof marquee];
static int marquee_len;

static Item *add(int x, int y, const Font *f, uint8_t fg, int bg, const char *utf8)
{
    if (page.count >= MAX_ITEMS)
        return &page.items[MAX_ITEMS - 1];
    Item *it = &page.items[page.count++];
    *it = (Item){ .x = (int16_t)x, .y = (int16_t)y, .f = f, .fg = fg, .bg = (int8_t)bg,
                  .adv = f->width };
    uint32_t cps[MAX_CHARS];
    it->len = (uint8_t)gfx_decode_utf8(utf8, cps, MAX_CHARS);
    for (int i = 0; i < it->len; i++)
        it->text[i] = (uint16_t)cps[i];
    return it;
}

// The code point of each of the VGA font's 256 cells: its sheet is in code
// page 437 order.
static void cp437_row(int row, uint16_t out[16])
{
    const Font *f = gfx_vga();
    for (int i = 0; i < 16; i++)
        out[i] = '?';
    for (int r = 0; r < f->range_count; r++) {
        const FontRange *range = &f->ranges[r];
        for (int k = 0; k < range->count; k++) {
            int cell = range->glyph + k;
            if (cell / 16 == row)
                out[cell % 16] = (uint16_t)(range->first + k);
        }
    }
}

static void add_fonts(void)
{
    add(16, 48, gfx_fortuna(), C_LIME, NO_BG,
        "Fortuna 7x14  The quick brown fox jumps over the lazy dog. 0123456789");
    add(16, 64, gfx_ibm(), C_CYAN, NO_BG,
        "IBM 8x16     The quick brown fox jumps over the lazy dog. 0123456789");
    add(16, 82, &font_toshiba, C_ORANGE, NO_BG,
        "Toshiba 8x15 The quick brown fox jumps over the lazy dog. 0123456789");
    add(16, 99, gfx_vga(), C_PINK, NO_BG,
        "VGA 8x16     The quick brown fox jumps over the lazy dog. 0123456789");
    add(16, 116, &font_tiny5, C_YELLOW, NO_BG,
        "Tiny5 6x9    The quick brown fox jumps over the lazy dog. 0123456789");
}

static void add_chart(void)
{
    add(16, 128, gfx_fortuna(), C_WHITE, NO_BG, "Code page 437:");
    for (int row = 0; row < 16; row++) {
        Item *it = add(16, 148 + row * 17, gfx_vga(), gfx_rainbow(row), NO_BG, "");
        cp437_row(row, it->text);
        it->len = 16;
        it->adv = 12;
    }
}

// A text-mode window on navy, with the 16 colors as backgrounds.
static void add_window(void)
{
    static const char *const rows[] = {
        "",
        " 16 colors, foreground or background:",
        "", "", "", "", "",
        " Symbols: ☺ ☻ ♥ ♦ ♣ ♠ ♫ ☼ ↑ ↓ "
        "→ ← ▲ ▼",
        " Shades:  ░░▒▒▓▓██    Blocks: ▄▀ "
        "▌▐ ■",
        " Lines:   ┌─┬─┐ ╔═╦═╗ "
        "╒═╤═╕ ╓─╥─╖",
        " Greek & maths: αßΓπΣσµτΦΘΩ "
        "±÷√°²∞≈",
        "",
    };
    static const uint8_t fg[] = {
        C_CYAN, C_WHITE, 0, 0, 0, 0, 0, C_YELLOW, C_SKY, C_LIME, C_PINK, C_CYAN,
    };
    const int wx = 240, wy = 148, cols = 48;
    for (int r = 0; r < 12; r++) {
        Item *it = add(wx, wy + r * 16, gfx_vga(), fg[r] ? fg[r] : C_CYAN, C_NAVY, rows[r]);
        bool edge = r == 0 || r == 11;
        for (int i = it->len; i < cols; i++)
            it->text[i] = edge ? 0x2550 : ' ';
        if (edge) {
            it->text[0] = r == 0 ? 0x2554 : 0x255A;
            it->text[cols - 1] = r == 0 ? 0x2557 : 0x255D;
        } else {
            memmove(it->text + 1, it->text, sizeof it->text[0] * (cols - 2));
            it->text[0] = it->text[cols - 1] = 0x2551;
        }
        it->len = cols;
    }
    add(wx + 17 * 8, wy, gfx_vga(), C_YELLOW, C_NAVY, " FORTUNA.TXT ");

    static const char *const names[16] = {
        "BLACK", "NAVY", "DK GREEN", "BLUE", "GREEN", "SKY", "LIME", "CYAN",
        "RED", "MAGENTA", "DK ORANGE", "VIOLET", "ORANGE", "PINK", "YELLOW", "WHITE",
    };
    for (int i = 0; i < 16; i++) {
        char name[16];
        snprintf(name, sizeof name, " %-9s", names[i]);
        bool dark = i <= C_BLUE || i == C_RED || i == C_MAGENTA;
        add(wx + 16 + (i % 4) * 11 * 8, wy + (2 + i / 4) * 16, gfx_vga(),
            dark ? C_WHITE : C_BLACK, i, name);
    }
}

static void add_anywhere(void)
{
    add(240, 352, gfx_fortuna(), C_WHITE, NO_BG, "...and placed anywhere, to the pixel:");
    for (int i = 0; i < 6; i++)
        add(250 + i * 62, 384 + gfx_sin(i * 40) * 16 / 127, &font_toshiba,
            gfx_rainbow(i * 2), NO_BG, "Fortuna");
}

static bool start(Framebuffer *fb)
{
    page.items = gfx_scratch(sizeof(Item) * MAX_ITEMS);
    if (page.items == nullptr)
        return false;
    page.count = page.item = page.pos = 0;
    fb_clear(fb, C_BLACK);
    gfx_page_title(fb, "TEXT & FONTS", "UTF-8 · 5 fonts · 16 colors · backgrounds",
                   "command 0x28; fonts upload with 0x11");
    add_fonts();
    add_chart();
    add_window();
    add_anywhere();
    if (marquee_len == 0)
        marquee_len = gfx_decode_utf8(marquee, marquee_text, (int)sizeof marquee);
    return true;
}

static void type_out(Framebuffer *fb)
{
    for (int n = 0; n < CHARS_PER_FRAME && page.item < page.count; n++) {
        const Item *it = &page.items[page.item];
        if (page.pos < it->len) {
            uint8_t bg = it->bg == NO_BG ? FONT_TRANSPARENT : (uint8_t)it->bg;
            font_draw_char(fb, (int16_t)(it->x + page.pos * it->adv), it->y, it->f,
                           it->text[page.pos], it->fg, bg);
        }
        if (++page.pos >= it->len) {
            page.pos = 0;
            page.item++;
        }
    }
}

static void draw_marquee(Framebuffer *fb, uint32_t frame)
{
    const Font *f = gfx_vga();
    const int period = marquee_len * f->width;
    fb_fill_rect(fb, 0, MARQUEE_Y, (uint16_t)fb->width, (uint16_t)f->height, C_NAVY);
    int off = (int)(frame * 2 % (uint32_t)period);
    for (int i = 0; i < marquee_len; i++) {
        int x = i * f->width - off;
        if (x < -f->width)
            x += period;
        if (x < fb->width)
            font_draw_char(fb, (int16_t)x, MARQUEE_Y, f, marquee_text[i], C_YELLOW,
                           FONT_TRANSPARENT);
    }
}

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    if (full && !start(fb))
        return;
    if (page.items == nullptr)
        return;
    type_out(fb);
    draw_marquee(fb, frame);
}

const DemoPage page_text = { "Text & fonts", FB_RES_640X480, false, draw, nullptr };
