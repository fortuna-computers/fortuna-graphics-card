// The demo's drawing helpers, in the style of fortuna-vga's demo: black
// background, flat colors, text in the built-in fonts (labels on a black box
// where they cross a picture) and big lettering made of scaled font pixels,
// optionally one rainbow color per font row.
#pragma once

#include "fonts/font.h"
#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Palette indices by name (framebuffer/palette.c).
enum {
    C_BLACK = 0,
    C_NAVY = 1,
    C_DARK_GREEN = 2,
    C_BLUE = 3,
    C_GREEN = 4,
    C_SKY = 5,
    C_LIME = 6,
    C_CYAN = 7,
    C_RED = 8,
    C_MAGENTA = 9,
    C_DARK_ORANGE = 10,
    C_VIOLET = 11,
    C_ORANGE = 12,
    C_PINK = 13,
    C_YELLOW = 14,
    C_WHITE = 15,
};

// Built-in fonts.
const Font *gfx_fortuna(void);   // 7x14
const Font *gfx_ibm(void);       // 8x16
const Font *gfx_vga(void);       // 8x16

// The rainbow big lettering cycles through.
uint8_t gfx_rainbow(int i);

// Text (UTF-8) in fg, transparent background; returns the x after it.
int gfx_text(Framebuffer *fb, int x, int y, const Font *f, uint8_t fg, const char *text);

// Text on a box of bg.
int gfx_text_bg(Framebuffer *fb, int x, int y, const Font *f, uint8_t fg, uint8_t bg,
                const char *text);

// Text centred on the screen's width.
void gfx_text_center(Framebuffer *fb, int y, const Font *f, uint8_t fg, const char *text);

int gfx_text_width(const Font *f, const char *text);

// One character with each font pixel drawn as an sx by sy block. phase >= 0
// colors font row r with gfx_rainbow(phase + r) instead of `color`.
void gfx_big_char(Framebuffer *fb, int x, int y, const Font *f, uint32_t ch, int sx, int sy,
                  uint8_t color, int phase);

// ASCII text in big characters.
void gfx_big_text(Framebuffer *fb, int x, int y, const Font *f, const char *text, int sx, int sy,
                  uint8_t color);

// Sine in 256 steps per turn, -127..127.
int gfx_sin(int a);
static inline int gfx_cos(int a)
{
    return gfx_sin(a + 64);
}

// Small deterministic random numbers (xorshift): lo..hi inclusive.
int gfx_random(int lo, int hi);

// Formats len bytes as hex lines, "24 10 00 ...", per_line bytes each; line i
// goes to lines[i]. Returns the lines used.
int gfx_hex_lines(const uint8_t *bytes, int len, int per_line, char lines[][64], int max_lines);
