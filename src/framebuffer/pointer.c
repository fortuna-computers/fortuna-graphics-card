#include "pointer.h"

// On the Pico the overlay runs in the video interrupt, once per screen line
// the pointer crosses: keep it (and the image) in RAM, away from flash cache
// misses. FORTUNA_PICO is set by the Pico project only.
#if FORTUNA_PICO
#define TIME_CRITICAL [[gnu::section(".time_critical.fb_pointer")]]
#else
#define TIME_CRITICAL
#endif

enum { BLACK = 0x0, WHITE = 0xF };

// One row per word, 2 bits per pixel, leftmost pixel in the highest bits:
// 11 = black, 00 = white, 10 = transparent. From fortuna-vga. Not const, so
// the Pico keeps it in RAM.
static uint32_t image[FB_POINTER_HEIGHT] = {
    0b111110101010101010101010,   // XX..........
    0b110011101010101010101010,   // XWX.........
    0b110000111010101010101010,   // XWWX........
    0b110000001110101010101010,   // XWWWX.......
    0b110000000011101010101010,   // XWWWWX......
    0b110000000000111010101010,   // XWWWWWX.....
    0b110000000000001110101010,   // XWWWWWWX....
    0b110000000000000011101010,   // XWWWWWWWX...
    0b110000001111111110101010,   // XWWWXXXX....
    0b110000111010101010101010,   // XWWX........
    0b110011101010101010101010,   // XWX.........
    0b111110101010101010101010,   // XX..........
};

static int clamp(int v, int low, int high)
{
    return v < low ? low : v > high ? high : v;
}

void fb_pointer_move(Framebuffer *fb, int dx, int dy)
{
    fb->pointer.x = (int16_t)clamp(fb->pointer.x + dx, 0, fb->width - 1);
    fb->pointer.y = (int16_t)clamp(fb->pointer.y + dy, 0, fb->height - 1);
}

TIME_CRITICAL
void fb_pointer_overlay_row(const Framebuffer *fb, FbPointerFrame p, int row, uint8_t *row_copy)
{
    if (!fb_pointer_on_row(p, row))
        return;
    uint32_t bits = image[row - p.y];
    int columns = fb->width - p.x < FB_POINTER_WIDTH ? fb->width - p.x : FB_POINTER_WIDTH;
    for (int i = 0; i < columns; i++) {
        uint32_t code = bits >> ((FB_POINTER_WIDTH - 1 - i) * 2) & 3;
        if (code != 0b11 && code != 0b00)
            continue;
        uint8_t color = code == 0b11 ? BLACK : WHITE;
        int x = p.x + i;
        uint8_t *byte = &row_copy[x / 2];
        *byte = x % 2 == 0 ? (uint8_t)((*byte & 0x0F) | color << 4)
                           : (uint8_t)((*byte & 0xF0) | color);
    }
}
