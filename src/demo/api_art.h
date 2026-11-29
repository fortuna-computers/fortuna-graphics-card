// Small pictures for the API reference's image and upload examples: two
// sprites written as text in the source, and a three-letter 5x7 font.
#pragma once

#include "fonts/font.h"
#include "framebuffer/framebuffer.h"

#include <stddef.h>
#include <stdint.h>

enum { SPRITE_CLEAR = 0 };   // color index of the sprites' transparent pixels

// One hex digit per pixel (the color index); '.' is transparent.
typedef struct {
    uint8_t w, h;
    const char *rows[16];
} Sprite;

extern const Sprite art_rocket;   // 16x16
extern const Sprite art_heart;    // 8x8

// The color at (x, y), or SPRITE_CLEAR for '.'.
uint8_t sprite_pixel(const Sprite *s, int x, int y);

// Draws the sprite at (x, y), every pixel as a scale x scale block,
// transformed like command 0x2A: flipped first, then turned clockwise by
// quarter turns. Transparent pixels are skipped.
void sprite_draw(Framebuffer *fb, int x, int y, const Sprite *s, int scale, bool flip_h,
                 bool flip_v, int quarter_turns);

// The sprite as an FVB file (format 0, transparent color SPRITE_CLEAR):
// returns its size, or 0 when out is too small.
size_t sprite_fvb(const Sprite *s, uint8_t *out, size_t max);

// The letters A, B and C, 5x7.
const Font *art_tiny_font(void);

// The same font as an FVF file: returns its size, or 0 when out is too small.
size_t art_tiny_fvf(uint8_t *out, size_t max);
