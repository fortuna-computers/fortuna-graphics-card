// The 16 ANSI colors on the card's palette (doc/DECISIONS.md: fortuna-vga's
// table). The palette has no grays: light gray (ANSI 7) shows as white, and
// gray (ANSI 8, and the mid grays of 256-color and true color) as the card
// color the setup menu chooses (sky blue by default).
#pragma once

#include <stdint.h>

// Card palette entries the terminal uses by name.
enum {
    TERM_BLACK = 0,
    TERM_SKY_BLUE = 5,  // gray, by default
    TERM_LIME = 6,      // the cursor
    TERM_WHITE = 15,
};

// ANSI color 0..15 to card color; gray is the card color for ANSI 8.
uint8_t colors_ansi(uint8_t index, uint8_t gray);

// Any other color (256-color index already turned into RGB, or true color):
// the nearest card color; grays to black, gray (the card color given) or white.
uint8_t colors_rgb(uint8_t r, uint8_t g, uint8_t b, uint8_t gray);
