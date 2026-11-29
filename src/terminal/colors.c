#include "colors.h"

// Card palette numbers (palette.c).
enum {
    BLUE = 3,
    GREEN = 4,
    SKY_BLUE = 5,
    LIME = 6,
    CYAN = 7,
    RED = 8,
    MAGENTA = 9,
    DARK_ORANGE = 10,
    VIOLET = 11,
    ORANGE = 12,
    YELLOW = 14,
    DARK_GRAY = SKY_BLUE,
};

static const uint8_t ansi[16] = {
    TERM_BLACK, RED, GREEN, ORANGE, BLUE, MAGENTA, SKY_BLUE, TERM_WHITE,
    DARK_GRAY, DARK_ORANGE, LIME, YELLOW, SKY_BLUE, VIOLET, CYAN, TERM_WHITE,
};

uint8_t colors_ansi(uint8_t index)
{
    return ansi[index & 15];
}

static uint8_t max3(uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t m = a > b ? a : b;
    return m > c ? m : c;
}

static uint8_t min3(uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t m = a < b ? a : b;
    return m < c ? m : c;
}

// The palette is the DAC's bits: red = bit 3, green = bits 2..1, blue = bit 0.
uint8_t colors_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    if (max3(r, g, b) - min3(r, g, b) < 32) {   // a gray
        uint8_t level = max3(r, g, b);
        return level < 48 ? TERM_BLACK : level < 160 ? DARK_GRAY : TERM_WHITE;
    }
    return (uint8_t)((r >= 128) << 3 | ((g + 42) / 85) << 1 | (b >= 128));
}
