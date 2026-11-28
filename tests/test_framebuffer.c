// Framebuffer tasks 6.1 (inline pixel access, hline) and 6.2 (clipping with
// signed 16-bit coordinates).
#include "check.h"
#include "reference.h"
#include "row_text.h"

#include "framebuffer/framebuffer.h"
#include "framebuffer/palette.h"

#include <string.h>

// A width-10 framebuffer filled with 5, one hline drawn in color 10 on row 1.
static const char *hline_row(int16_t x, int16_t len)
{
    Framebuffer fb;
    fb_init(&fb, 10, 3);
    memset(fb.pixels, 0x55, (size_t)fb.stride * (size_t)fb.height);
    fb_hline(&fb, x, 1, len, 0xA);
    CHECK_ROW(&fb, 0, "5555555555");   // neighbors untouched
    CHECK_ROW(&fb, 2, "5555555555");
    static char row[11];
    strcpy(row, row_text(&fb, 1));
    fb_free(&fb);
    return row;
}

static void test_hline_alignment(void)
{
    CHECK(strcmp(hline_row(2, 4), "55aaaa5555") == 0);   // even start, even end
    CHECK(strcmp(hline_row(1, 4), "5aaaa55555") == 0);   // odd start, odd end
    CHECK(strcmp(hline_row(1, 5), "5aaaaa5555") == 0);   // odd start, even end
    CHECK(strcmp(hline_row(2, 3), "55aaa55555") == 0);   // even start, odd end
    CHECK(strcmp(hline_row(3, 1), "555a555555") == 0);   // single odd pixel
    CHECK(strcmp(hline_row(4, 1), "5555a55555") == 0);   // single even pixel
    CHECK(strcmp(hline_row(0, 10), "aaaaaaaaaa") == 0);  // whole row
}

static void test_hline_empty(void)
{
    CHECK(strcmp(hline_row(3, 0), "5555555555") == 0);
    CHECK(strcmp(hline_row(3, -4), "5555555555") == 0);
}

static void test_hline_clipping(void)
{
    CHECK(strcmp(hline_row(-3, 5), "aa55555555") == 0);   // clipped left
    CHECK(strcmp(hline_row(7, 8), "5555555aaa") == 0);    // clipped right
    CHECK(strcmp(hline_row(-5, 20), "aaaaaaaaaa") == 0);  // clipped both sides
    CHECK(strcmp(hline_row(-10, 10), "5555555555") == 0); // ends just left
    CHECK(strcmp(hline_row(10, 5), "5555555555") == 0);   // starts just right
}

static void test_hline_extreme_coordinates(void)
{
    CHECK(strcmp(hline_row(INT16_MAX, INT16_MAX), "5555555555") == 0);
    CHECK(strcmp(hline_row(INT16_MIN, INT16_MAX), "5555555555") == 0); // ends at -1
    CHECK(strcmp(hline_row(-30000, INT16_MAX), "aaaaaaaaaa") == 0);
    CHECK(strcmp(hline_row(INT16_MIN, INT16_MIN), "5555555555") == 0);
}

static void test_hline_rows_out_of_range(void)
{
    Framebuffer fb;
    CHECK(fb_init(&fb, 4, 2));
    fb_hline(&fb, 0, -1, 4, 15);
    fb_hline(&fb, 0, 2, 4, 15);
    fb_hline(&fb, 0, INT16_MIN, 4, 15);
    fb_hline(&fb, 0, INT16_MAX, 4, 15);
    CHECK(fb.pixels[0] == 0 && fb.pixels[1] == 0 && fb.pixels[2] == 0 && fb.pixels[3] == 0);
    fb_free(&fb);
}

static void test_hline_odd_width_leaves_padding(void)
{
    Framebuffer fb;
    CHECK(fb_init(&fb, 7, 1));
    fb_hline(&fb, -1, 0, 100, 0xC);
    CHECK_ROW(&fb, 0, "ccccccc");
    CHECK(fb.pixels[3] == 0xC0);   // padding nibble stays 0
    fb_free(&fb);
}

static void test_color_masked(void)
{
    Framebuffer fb;
    CHECK(fb_init(&fb, 6, 1));
    fb_set_pixel(&fb, 0, 0, 0x1A);
    fb_set_pixel(&fb, 1, 0, 0xF3);
    fb_hline(&fb, 2, 0, 4, 0x27);
    CHECK_ROW(&fb, 0, "a37777");
    fb_free(&fb);
}

static void test_pixel_clipping_extremes(void)
{
    Framebuffer fb;
    CHECK(fb_init(&fb, 4, 2));
    fb_set_pixel(&fb, INT16_MIN, 0, 15);
    fb_set_pixel(&fb, INT16_MAX, 0, 15);
    fb_set_pixel(&fb, 0, INT16_MIN, 15);
    fb_set_pixel(&fb, 0, INT16_MAX, 15);
    CHECK(fb.pixels[0] == 0 && fb.pixels[1] == 0 && fb.pixels[2] == 0 && fb.pixels[3] == 0);
    CHECK(fb_get_pixel(&fb, INT16_MIN, INT16_MAX) == 0);
    fb_free(&fb);
}

// A picture of hlines in every color, alignment and clipping case.
static void test_hline_reference(void)
{
    Framebuffer fb;
    CHECK(fb_init(&fb, 32, 20));
    for (int color = 0; color < 16; color++)
        fb_hline(&fb, (int16_t)(color % 2), (int16_t)color, (int16_t)(16 + color), (uint8_t)color);
    fb_hline(&fb, -8, 16, 12, 12);    // clipped left
    fb_hline(&fb, 25, 17, 12, 10);    // clipped right
    fb_hline(&fb, -5, 18, 50, 9);     // clipped both sides
    fb_hline(&fb, 3, 19, 1, 15);      // single pixel
    CHECK(reference_match(&fb, "hline"));
    fb_free(&fb);
}

// Colors 0, 1, 14 (odd width, so the last byte holds padding).
static void test_to_rgb(void)
{
    Framebuffer fb;
    CHECK(fb_init(&fb, 3, 1));
    fb_set_pixel(&fb, 1, 0, 1);
    fb_set_pixel(&fb, 2, 0, 14);

    uint8_t rgb[9];
    fb_to_rgb(&fb, rgb, 3);
    const uint8_t want_rgb[9] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0xC2, 0xFF, 0xEA, 0x40 };
    CHECK(memcmp(rgb, want_rgb, sizeof rgb) == 0);

    uint8_t rgba[12];
    fb_to_rgb(&fb, rgba, 4);
    const uint8_t want_rgba[12] = { 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0xC2, 0xFF,
                                    0xFF, 0xEA, 0x40, 0xFF };
    CHECK(memcmp(rgba, want_rgba, sizeof rgba) == 0);
    fb_free(&fb);
}

int main(void)
{
    test_hline_alignment();
    test_hline_empty();
    test_hline_clipping();
    test_hline_extreme_coordinates();
    test_hline_rows_out_of_range();
    test_hline_odd_width_leaves_padding();
    test_color_masked();
    test_pixel_clipping_extremes();
    test_hline_reference();
    test_to_rgb();
    return check_exit_code();
}
