// The 16 ANSI colors on the card's palette (doc/DECISIONS.md: fortuna-vga's
// table). The palette has no grays, so dark gray shows as sky blue and light
// gray as white.
#pragma once

#include <stdint.h>

// Card palette entries the terminal uses by name.
enum {
    TERM_BLACK = 0,
    TERM_LIME = 6,      // the cursor
    TERM_WHITE = 15,
    TERM_DEFAULT_FG = TERM_WHITE,
    TERM_DEFAULT_BG = TERM_BLACK,
};

// ANSI color 0..15 to card color.
uint8_t colors_ansi(uint8_t index);

// Any other color (256-color index already turned into RGB, or true color):
// the nearest card color, grays to black, dark gray (sky blue) or white.
uint8_t colors_rgb(uint8_t r, uint8_t g, uint8_t b);
