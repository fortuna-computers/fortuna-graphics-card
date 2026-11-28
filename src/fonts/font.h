// In-memory font (doc/modules/fonts.md): the format the card draws text
// from, for built-in fonts (const, in flash) and uploaded ones (slot
// memory) alike.
//
// Glyphs are stored one after another, sliced out of the FVF sheet: each
// glyph is `height` pixel rows of `row_bytes` bytes, 1 = ink, leftmost pixel
// in bit 7 of the row's first byte, padding bits 0. Ranges are sorted by
// first code point (binary search); each knows the index of its first glyph,
// since the sheet keeps the order of the FVF range table.
//
// Lookup (font_glyph, utf8) has no framebuffer dependency, so the
// framebuffer's FPS overlay can use it; drawing into a framebuffer is
// font_draw_char / font_draw_text (text.c).
#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct Framebuffer Framebuffer;

typedef struct {
    uint32_t first;    // first code point
    uint16_t count;    // number of characters
    uint16_t glyph;    // index of the range's first glyph
} FontRange;

typedef struct {
    uint8_t width, height;     // in pixels
    uint8_t row_bytes;         // (width + 7) / 8
    uint8_t range_count;
    uint16_t glyph_count;
    uint16_t replacement;      // glyph drawn for code points not in the font
    const FontRange *ranges;   // sorted by first, not overlapping
    const uint8_t *glyphs;     // glyph_count * font_glyph_size bytes
} Font;

// Background color meaning "leave the pixels under the background alone"
// (the text command's 255).
enum { FONT_TRANSPARENT = 255 };

static inline size_t font_glyph_size(const Font *f)
{
    return (size_t)f->row_bytes * f->height;
}

// The glyph for a code point, or the replacement glyph when the font has
// none (also for values beyond U+10FFFF, such as UTF8_INVALID).
const uint8_t *font_glyph(const Font *f, uint32_t code_point);

// Draws one character with its top-left corner at (x, y): ink in fg, the
// rest of the cell in bg, or left alone when bg > 15 (FONT_TRANSPARENT).
// Clipped like every drawing.
void font_draw_char(Framebuffer *fb, int16_t x, int16_t y, const Font *f, uint32_t code_point,
                    uint8_t fg, uint8_t bg);

// Draws len bytes of UTF-8 text as one line (no line breaks, no wrapping);
// malformed UTF-8 draws the replacement character. Returns the x after the
// last character.
int font_draw_text(Framebuffer *fb, int16_t x, int16_t y, const Font *f, uint8_t fg, uint8_t bg,
                   const char *utf8, size_t len);
