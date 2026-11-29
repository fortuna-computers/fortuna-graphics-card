// The demo's drawing helpers, in the style of fortuna-vga's demo: black
// background, flat colors, text in the built-in fonts (labels on a black box
// where they cross a picture) and big lettering made of scaled font pixels,
// optionally one rainbow color per font row.
#pragma once

#include "fonts/font.h"
#include "framebuffer/framebuffer.h"

#include <stddef.h>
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

// Decodes UTF-8 text into code points (at most max); returns the count.
int gfx_decode_utf8(const char *text, uint32_t *out, int max);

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

// Starts the sequence over. Called when a page is entered, so each page draws
// the same numbers whatever ran before it: how many the menu's starfield uses
// depends on float results that differ between the PC and the Pi.
void gfx_random_restart(void);

// Scratch memory for the page on screen (only one page draws at a time):
// at least `size` bytes, whose contents the next page may overwrite; null,
// logged, when size is beyond GFX_SCRATCH_SIZE. Static, so the demo's tables
// don't fragment the heap that the framebuffer modes come from.
enum { GFX_SCRATCH_SIZE = 10240 };
void *gfx_scratch(size_t size);

// Random float in lo..hi.
float gfx_random_f(float lo, float hi);

// Filled ellipse with radii rx, ry (balls in 640x240 are rx = 2 * ry).
void gfx_disc(Framebuffer *fb, int cx, int cy, int rx, int ry, uint8_t color);

// Draws an FVB file (raw or RLE) with its top-left corner at (x, y), all
// pixels opaque. False, logged, on a bad file.
bool gfx_draw_fvb(Framebuffer *fb, int x, int y, const uint8_t *fvb, size_t size);

// A page's heading, as on the API pages: a big yellow title (VGA font at
// 2x2, navy shadow) at (16, 6) and up to two lines on its right (sky, then
// blue); either line may be null.
void gfx_page_title(Framebuffer *fb, const char *title, const char *line1, const char *line2);

// Formats len bytes as hex lines, "24 10 00 ...", per_line bytes each; line i
// goes to lines[i]. Returns the lines used.
int gfx_hex_lines(const uint8_t *bytes, int len, int per_line, char lines[][64], int max_lines);
