// Task 6.6: fb_scroll against a pixel-by-pixel model, for even and odd
// widths, every offset across and past the framebuffer size (even and odd,
// both directions, combined), and the extremes of int16_t.
#include "check.h"
#include "row_text.h"

#include "framebuffer/framebuffer.h"

#include <stdio.h>
#include <string.h>

enum { BG = 0xE };

// Every pixel a different-looking color, never BG, so a misplaced or stale
// pixel shows.
static void fill_pattern(Framebuffer *fb)
{
    for (int y = 0; y < fb->height; y++)
        for (int x = 0; x < fb->width; x++)
            fb_set_pixel(fb, (int16_t)x, (int16_t)y, (uint8_t)((x * 3 + y * 5) % 14));
}

// The model: new pixel (x, y) is old pixel (x + dx, y + dy), or BG outside.
static bool scroll_matches(int w, int h, int dx, int dy)
{
    Framebuffer before = {}, fb = {};
    fb_init(&before, w, h);
    fb_init(&fb, w, h);
    fill_pattern(&before);
    fill_pattern(&fb);
    fb_scroll(&fb, (int16_t)dx, (int16_t)dy, BG);

    bool ok = true;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int sx = x + dx, sy = y + dy;
            uint8_t want = fb_inside(&before, sx, sy)
                ? fb_get_pixel(&before, (int16_t)sx, (int16_t)sy) : BG;
            if (fb_get_pixel(&fb, (int16_t)x, (int16_t)y) != want)
                ok = false;
        }
        // Odd widths: the padding nibble at the end of each row stays 0.
        if (w % 2 == 1 && (fb.pixels[y * fb.stride + fb.stride - 1] & 0x0F) != 0)
            ok = false;
    }
    if (!ok)
        fprintf(stderr, "scroll %dx%d by (%d, %d) differs from the model\n", w, h, dx, dy);
    fb_free(&before);
    fb_free(&fb);
    return ok;
}

static void test_all_offsets(void)
{
    const int widths[] = { 1, 2, 7, 8, 9, 10 };
    for (size_t i = 0; i < sizeof widths / sizeof widths[0]; i++) {
        int w = widths[i], h = 5;
        for (int dy = -h - 1; dy <= h + 1; dy++)
            for (int dx = -w - 1; dx <= w + 1; dx++)
                CHECK(scroll_matches(w, h, dx, dy));
    }
}

static void test_extreme_offsets(void)
{
    CHECK(scroll_matches(9, 4, INT16_MIN, 0));
    CHECK(scroll_matches(9, 4, INT16_MAX, 0));
    CHECK(scroll_matches(9, 4, 0, INT16_MIN));
    CHECK(scroll_matches(9, 4, 0, INT16_MAX));
    CHECK(scroll_matches(9, 4, INT16_MIN, INT16_MIN));
}

// A full-size screen, the sizes the card really scrolls.
static void test_screen_size(void)
{
    CHECK(scroll_matches(640, 480, 0, 16));
    CHECK(scroll_matches(640, 480, 0, -16));
    CHECK(scroll_matches(640, 480, 8, 0));
    CHECK(scroll_matches(320, 240, -3, 7));
}

// Readable example of the sign convention: positive dx moves content left,
// positive dy moves it up.
static void test_direction(void)
{
    Framebuffer fb = {};
    fb_init(&fb, 6, 3);
    fb_set_pixel(&fb, 2, 1, 0xA);
    fb_scroll(&fb, 1, 1, 0);
    CHECK_ROW(&fb, 0, "0a0000");
    CHECK_ROW(&fb, 1, "000000");
    fb_scroll(&fb, -3, -2, 5);
    CHECK_ROW(&fb, 0, "555555");
    CHECK_ROW(&fb, 1, "555555");
    CHECK_ROW(&fb, 2, "5550a0");
    fb_free(&fb);
}

int main(void)
{
    test_direction();
    test_all_offsets();
    test_extreme_offsets();
    test_screen_size();
    return check_exit_code();
}
