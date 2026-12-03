// Framebuffer tasks 6.1 (inline pixel access, hline) and 6.2 (clipping with
// signed 16-bit coordinates); fb_copy_rects (task 17.6); the rubber band
// (task 17.10).
#include "check.h"
#include "reference.h"
#include "row_text.h"

#include "framebuffer/band.h"
#include "framebuffer/corner_dots.h"
#include "framebuffer/framebuffer.h"
#include "framebuffer/palette.h"

#include <string.h>

// A width-10 framebuffer filled with 5, one hline drawn in color 10 on row 1.
static const char *hline_row(int16_t x, int16_t len)
{
    Framebuffer fb = {};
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
    Framebuffer fb = {};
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
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 7, 1));
    fb_hline(&fb, -1, 0, 100, 0xC);
    CHECK_ROW(&fb, 0, "ccccccc");
    CHECK(fb.pixels[3] == 0xC0);   // padding nibble stays 0
    fb_free(&fb);
}

static void test_color_masked(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 6, 1));
    fb_set_pixel(&fb, 0, 0, 0x1A);
    fb_set_pixel(&fb, 1, 0, 0xF3);
    fb_hline(&fb, 2, 0, 4, 0x27);
    CHECK_ROW(&fb, 0, "a37777");
    fb_free(&fb);
}

static void test_pixel_clipping_extremes(void)
{
    Framebuffer fb = {};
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
    Framebuffer fb = {};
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
    Framebuffer fb = {};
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

// Rows with the corner dots drawn on, as the outputs do it.
static void with_dots(const Framebuffer *fb, Framebuffer *screen)
{
    CHECK(fb_init(screen, fb->width, fb->height));
    for (int y = 0; y < fb->height; y++) {
        uint8_t *row = &screen->pixels[y * screen->stride];
        memcpy(row, &fb->pixels[y * fb->stride], (size_t)fb->stride);
        fb_corner_dots_overlay_row(fb, y, row);
    }
}

// Black corners turn dark green; other colors and other pixels stay. Odd and
// even widths (the right corner in a low or high nibble).
static void test_corner_dots(void)
{
    for (int width = 4; width <= 5; width++) {
        Framebuffer fb = {}, screen = {};   // fb_init keeps edge_frame: start it off
        CHECK(fb_init(&fb, width, 3));
        fb_set_pixel(&fb, (int16_t)(width - 1), 2, 7);   // bottom-right not black
        uint8_t before[3 * 3];
        memcpy(before, fb.pixels, (size_t)fb.stride * 3);
        with_dots(&fb, &screen);
        CHECK_ROW(&screen, 0, width == 4 ? "2002" : "20002");
        CHECK_ROW(&screen, 1, width == 4 ? "0000" : "00000");
        CHECK_ROW(&screen, 2, width == 4 ? "2007" : "20007");
        CHECK(memcmp(fb.pixels, before, (size_t)fb.stride * 3) == 0);   // never touched
        fb_free(&screen);
        fb_free(&fb);
    }

    // A one-row screen: both rows are row 0; a one-pixel one: one dot.
    Framebuffer fb = {}, screen = {};   // fb_init keeps edge_frame: start it off
    CHECK(fb_init(&fb, 1, 1));
    with_dots(&fb, &screen);
    CHECK_ROW(&screen, 0, "2");
    fb_free(&screen);
    fb_free(&fb);

    // The screen conversion (emulator windows, test capture) draws them too.
    CHECK(fb_init(&fb, 2, 2));
    fb_set_pixel(&fb, 1, 1, 15);
    uint8_t rgb[2 * 2 * 3];
    fb_screen_to_rgb(&fb, fb_pointer_frame(&fb), rgb, 3);
    CHECK(rgb[0] == 0x00 && rgb[1] == 0x3D && rgb[2] == 0x00);    // (0, 0) dark green
    CHECK(rgb[9] == 0xFA && rgb[10] == 0xFA && rgb[11] == 0xFA);  // (1, 1) white stays
    fb_free(&fb);
}

// The edge frame: every pixel on the four edges white, whatever its color;
// the corner dots give way to it. Off again, the dots are back.
static void test_edge_frame(void)
{
    for (int width = 4; width <= 5; width++) {
        Framebuffer fb = { 0 }, screen;
        CHECK(fb_init(&fb, width, 4));
        fb_set_pixel(&fb, 1, 1, 7);
        fb_set_pixel(&fb, 0, 2, 8);
        uint8_t before[3 * 4];
        memcpy(before, fb.pixels, (size_t)fb.stride * 4);
        CHECK(!fb_edge_frame_shown(&fb));   // off at start
        fb_edge_frame_show(&fb, true);
        for (int y = 0; y < 4; y++)
            CHECK(fb_corner_dots_on_row(&fb, y));
        with_dots(&fb, &screen);
        CHECK_ROW(&screen, 0, width == 4 ? "ffff" : "fffff");
        CHECK_ROW(&screen, 1, width == 4 ? "f70f" : "f700f");
        CHECK_ROW(&screen, 2, width == 4 ? "f00f" : "f000f");
        CHECK_ROW(&screen, 3, width == 4 ? "ffff" : "fffff");
        CHECK(memcmp(fb.pixels, before, (size_t)fb.stride * 4) == 0);   // never touched
        fb_free(&screen);

        fb_edge_frame_show(&fb, false);
        CHECK(!fb_corner_dots_on_row(&fb, 1));
        with_dots(&fb, &screen);
        CHECK_ROW(&screen, 0, width == 4 ? "2002" : "20002");
        CHECK_ROW(&screen, 2, width == 4 ? "8000" : "80000");
        fb_free(&screen);
        fb_free(&fb);
    }

    // It survives a mode switch, like the FPS overlay.
    Framebuffer fb = { 0 };
    CHECK(fb_init(&fb, 2, 2));
    fb_edge_frame_show(&fb, true);
    fb_free(&fb);
    CHECK(fb_init(&fb, 3, 3));
    CHECK(fb_edge_frame_shown(&fb));
    fb_free(&fb);
}

// Clip (GUI mode): drawing coordinates moved by (dx, dy), and only the
// region's boxes written, by every pixel writer (set_pixel, hline, packed
// pixels) and by clear.
static void test_clip(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 10, 3));
    static const FbRect boxes[] = { { 1, 0, 4, 2 }, { 6, 1, 9, 3 } };
    fb_set_clip(&fb, 2, 1, boxes, 2);
    CHECK(fb.clip.view.left == -1 && fb.clip.view.top == -1);   // bounds 1,0 - 9,3
    CHECK(fb.clip.view.right == 7 && fb.clip.view.bottom == 2);

    fb_hline(&fb, -5, 0, 20, 7);   // screen row 1: both boxes
    fb_set_pixel(&fb, 0, 1, 3);    // screen 2,2: outside both boxes
    fb_set_pixel(&fb, 5, 1, 4);    // screen 7,2: second box
    static const uint8_t packed[] = { 0x12, 0x34, 0x56, 0x78, 0x9A };
    fb_draw_packed(&fb, -3, -1, packed, 0, 10, 0xFF);   // screen row 0: first box
    CHECK(fb_get_pixel(&fb, 7, 2) == 4);   // reads are on screen, whatever the clip
    fb_clip_none(&fb);
    CHECK_ROW(&fb, 0, "0345000000");
    CHECK_ROW(&fb, 1, "0777007770");
    CHECK_ROW(&fb, 2, "0000000400");

    fb_set_clip(&fb, 2, 1, boxes, 2);
    fb_clear(&fb, 9);
    fb_clip_none(&fb);
    CHECK_ROW(&fb, 0, "0999000000");
    CHECK_ROW(&fb, 1, "0999009990");
    CHECK_ROW(&fb, 2, "0000009990");

    fb_set_clip(&fb, 0, 0, boxes, 0);   // nothing may be drawn
    fb_clear(&fb, 1);
    fb_fill_rect(&fb, 0, 0, 10, 3, 1);
    fb_set_pixel(&fb, 0, 0, 1);
    fb_clip_none(&fb);
    CHECK_ROW(&fb, 0, "0999000000");

    fb_set_clip(&fb, -100, 0, boxes, 1);   // one box: no lookups, just the view
    CHECK(fb.clip.boxes == nullptr && fb.clip.view.left == 101 && fb.clip.view.right == 104);
    fb_fill_rect(&fb, 0, 0, 200, 1, 2);
    fb_clip_none(&fb);
    CHECK_ROW(&fb, 0, "0222000000");

    fb_set_clip(&fb, 5, 5, boxes, 2);
    CHECK(fb_set_mode(&fb, FB_RES_320X240, false));   // a mode switch drops the clip
    CHECK(fb.clip.boxes == nullptr && fb.clip.dx == 0 && fb.clip.view.right == 320);
    fb_free(&fb);
}

// fb_copy_rects against a copy through a separate buffer: two rectangles
// side by side and one below, moved by every small offset (odd and even,
// overlapping themselves and each other), on an odd-width buffer.
enum { COPY_W = 33, COPY_H = 20 };

static uint8_t pattern(int x, int y)
{
    return (uint8_t)((x * 7 + y * 3 + x * y) % 16);
}

static void test_copy_rects(void)
{
    static const FbRect boxes[3] = { { 8, 5, 15, 9 }, { 15, 5, 22, 12 }, { 9, 12, 20, 14 } };
    Framebuffer fb = {};
    CHECK(fb_init(&fb, COPY_W, COPY_H));
    int failures = 0;
    for (int dy = -4; dy <= 4; dy++)
        for (int dx = -5; dx <= 5; dx++) {
            uint8_t want[COPY_H][COPY_W];
            for (int y = 0; y < COPY_H; y++)
                for (int x = 0; x < COPY_W; x++) {
                    fb_write_pixel(&fb, x, y, pattern(x, y));
                    want[y][x] = pattern(x, y);
                }
            for (int k = 0; k < 3; k++)
                for (int y = boxes[k].top; y < boxes[k].bottom; y++)
                    for (int x = boxes[k].left; x < boxes[k].right; x++)
                        want[y + dy][x + dx] = pattern(x, y);
            CHECK(fb_copy_rects(&fb, boxes, 3, (int16_t)dx, (int16_t)dy));
            for (int y = 0; y < COPY_H; y++)
                for (int x = 0; x < COPY_W; x++)
                    failures += fb_get_pixel(&fb, (int16_t)x, (int16_t)y) != want[y][x];
            failures += (fb.pixels[fb.stride - 1] & 0x0F) != 0;   // padding nibble stays 0
        }
    CHECK(failures == 0);

    // Refused, nothing copied: a destination off the buffer, too many boxes.
    memset(fb.pixels, 0, (size_t)fb.stride * COPY_H);
    fb_write_pixel(&fb, 0, 0, 7);
    CHECK(!fb_copy_rects(&fb, &(FbRect){ 0, 0, 2, 2 }, 1, -1, 0));
    CHECK(!fb_copy_rects(&fb, boxes, FB_COPY_MAX_RECTS + 1, 1, 0));
    CHECK(fb_get_pixel(&fb, 0, 0) == 7 && fb_get_pixel(&fb, 1, 0) == 0);
    CHECK(fb_copy_rects(&fb, boxes, 0, 1, 0));
    fb_free(&fb);
}

// Rows with the rubber band drawn on, as the outputs do it.
static void with_band(const Framebuffer *fb, Framebuffer *screen)
{
    CHECK(fb_init(screen, fb->width, fb->height));
    FbBandFrame band = fb_band_frame(fb);
    for (int y = 0; y < fb->height; y++) {
        uint8_t *row = &screen->pixels[y * screen->stride];
        memcpy(row, &fb->pixels[y * fb->stride], (size_t)fb->stride);
        fb_band_overlay_row(fb, band, y, row);
    }
}

// Shows the band at rect on fb and checks the screen's rows against want.
static void check_band(Framebuffer *fb, FbRect rect, const char *const *want)
{
    Framebuffer screen = {};
    fb_band_show(fb, rect);
    with_band(fb, &screen);
    for (int y = 0; y < fb->height; y++)
        CHECK_ROW(&screen, y, want[y]);
    fb_free(&screen);
}

// The band inverts the outline's pixels (c becomes 15 - c), 1 pixel wide,
// never touching the framebuffer; edges off the screen aren't drawn; a
// hidden band draws nothing; freeing or switching the mode hides it.
static void test_band(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 9, 7));
    for (int y = 0; y < 7; y++)
        for (int x = 0; x < 9; x++)
            fb_set_pixel(&fb, (int16_t)x, (int16_t)y, (uint8_t)(x + y));
    uint8_t before[5 * 7];
    memcpy(before, fb.pixels, sizeof before);
    CHECK(!fb_band_frame(&fb).on);

    // Odd left, even right: the span's ends are nibbles.
    check_band(&fb, (FbRect){ 1, 1, 8, 5 },
               (const char *const[]){ "012345678", "1dcba9879", "2c456786a", "3b567895b",
                                      "4a987654c", "56789abcd", "6789abcde" });
    FbBandFrame b = fb_band_frame(&fb);
    CHECK(b.on && b.rect.left == 1 && b.rect.top == 1 && b.rect.right == 8 && b.rect.bottom == 5);
    // Even left, odd right; the top row is the screen's.
    check_band(&fb, (FbRect){ 2, 0, 5, 2 },
               (const char *const[]){ "01dcb5678", "12cba6789", "23456789a", "3456789ab",
                                      "456789abc", "56789abcd", "6789abcde" });
    // Only the bottom edge is on the screen.
    check_band(&fb, (FbRect){ -2, -1, 20, 3 },
               (const char *const[]){ "012345678", "123456789", "dcba98765", "3456789ab",
                                      "456789abc", "56789abcd", "6789abcde" });
    // One pixel wide: the column once.
    check_band(&fb, (FbRect){ 3, 0, 4, 3 },
               (const char *const[]){ "012c45678", "123b56789", "234a6789a", "3456789ab",
                                      "456789abc", "56789abcd", "6789abcde" });
    CHECK(memcmp(fb.pixels, before, sizeof before) == 0);   // never touched

    fb_band_hide(&fb);
    check_band(&fb, (FbRect){}, (const char *const[]){ "012345678", "123456789", "23456789a",
                                                      "3456789ab", "456789abc", "56789abcd",
                                                      "6789abcde" });
    fb_band_hide(&fb);
    CHECK(!fb_band_frame(&fb).on);

    // The screen conversion (emulator windows, test capture) draws it too.
    fb_band_show(&fb, (FbRect){ 0, 0, 2, 2 });
    uint8_t rgb[9 * 7 * 3], plain[9 * 7 * 3];
    fb_screen_to_rgb(&fb, fb_pointer_frame(&fb), rgb, 3);
    fb_to_rgb(&fb, plain, 3);
    CHECK(memcmp(&rgb[9 * 3], &plain[9 * 3], sizeof rgb - 9 * 3) != 0);   // row 1 inverted
    CHECK(memcmp(&rgb[3 * 9 * 3], &plain[3 * 9 * 3], sizeof rgb - 3 * 9 * 3) == 0);

    fb_free(&fb);
    CHECK(!fb_band_frame(&fb).on);
}

int main(void)
{
    test_copy_rects();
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
    test_corner_dots();
    test_edge_frame();
    test_clip();
    test_band();
    return check_exit_code();
}
