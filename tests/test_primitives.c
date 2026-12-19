// Framebuffer task 6.3: clear, line, rectangle, circle, polyline, polygon;
// dotted line, dotted rectangle and bevel (0x2F-0x31).
#include "check.h"
#include "reference.h"
#include "row_text.h"

#include "framebuffer/framebuffer.h"

#include <string.h>

static bool all_zero(const Framebuffer *fb)
{
    for (int i = 0; i < fb->stride * fb->height; i++)
        if (fb->pixels[i] != 0)
            return false;
    return true;
}

// True if every pixel set in outline is also set in fill.
static bool covers(const Framebuffer *fill, const Framebuffer *outline)
{
    for (int y = 0; y < outline->height; y++)
        for (int x = 0; x < outline->width; x++)
            if (fb_get_pixel(outline, (int16_t)x, (int16_t)y) != 0 &&
                fb_get_pixel(fill, (int16_t)x, (int16_t)y) == 0)
                return false;
    return true;
}

static void test_clear(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 7, 2));
    fb_set_pixel(&fb, 2, 1, 9);
    fb_clear(&fb, 3);
    CHECK_ROW(&fb, 0, "3333333");
    CHECK_ROW(&fb, 1, "3333333");
    CHECK((fb.pixels[3] & 0x0F) == 0);   // padding nibble untouched
    fb_free(&fb);
}

static void test_line_straight(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 7, 5));
    fb_line(&fb, 1, 0, 5, 0, 1);    // horizontal
    fb_line(&fb, 4, 1, 2, 1, 2);    // horizontal, reversed
    fb_line(&fb, 6, 1, 6, 4, 3);    // vertical
    fb_line(&fb, 0, 4, 0, 4, 4);    // single point
    CHECK_ROW(&fb, 0, "0111110");
    CHECK_ROW(&fb, 1, "0022203");
    CHECK_ROW(&fb, 2, "0000003");
    CHECK_ROW(&fb, 3, "0000003");
    CHECK_ROW(&fb, 4, "4000003");
    fb_free(&fb);
}

static void test_line_diagonal(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 7, 3));
    fb_line(&fb, 0, 0, 6, 2, 1);
    CHECK_ROW(&fb, 0, "1100000");
    CHECK_ROW(&fb, 1, "0011100");
    CHECK_ROW(&fb, 2, "0000011");
    fb_free(&fb);

    CHECK(fb_init(&fb, 4, 4));
    fb_line(&fb, 3, 0, 0, 3, 5);
    CHECK_ROW(&fb, 0, "0005");
    CHECK_ROW(&fb, 1, "0050");
    CHECK_ROW(&fb, 2, "0500");
    CHECK_ROW(&fb, 3, "5000");
    fb_free(&fb);
}

// A line and its reverse draw the same pixels, shallow or steep.
static void test_line_reversible(void)
{
    static const int16_t ends[][4] = {
        {0, 0, 9, 4}, {0, 0, 4, 9}, {9, 0, 0, 3}, {2, 9, 7, 0}, {0, 1, 9, 2},
    };
    for (size_t i = 0; i < sizeof ends / sizeof ends[0]; i++) {
        Framebuffer a = {}, b = {};
        CHECK(fb_init(&a, 10, 10) && fb_init(&b, 10, 10));
        fb_line(&a, ends[i][0], ends[i][1], ends[i][2], ends[i][3], 1);
        fb_line(&b, ends[i][2], ends[i][3], ends[i][0], ends[i][1], 1);
        CHECK(memcmp(a.pixels, b.pixels, (size_t)a.stride * (size_t)a.height) == 0);
        fb_free(&a);
        fb_free(&b);
    }
}

static void test_line_extremes(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 4, 4));
    fb_line(&fb, INT16_MIN, INT16_MIN, INT16_MAX, INT16_MAX, 2);   // through (0,0)
    fb_line(&fb, INT16_MIN, 1, INT16_MAX, 1, 7);
    fb_line(&fb, INT16_MAX, INT16_MIN, INT16_MAX, INT16_MAX, 9);   // off-screen
    CHECK_ROW(&fb, 0, "2000");
    CHECK_ROW(&fb, 1, "7777");
    CHECK_ROW(&fb, 2, "0020");
    CHECK_ROW(&fb, 3, "0002");
    fb_free(&fb);
}

static void test_rect(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 6, 5));
    fb_rect(&fb, 1, 1, 4, 3, 0xC);
    CHECK_ROW(&fb, 0, "000000");
    CHECK_ROW(&fb, 1, "0cccc0");
    CHECK_ROW(&fb, 2, "0c00c0");
    CHECK_ROW(&fb, 3, "0cccc0");
    CHECK_ROW(&fb, 4, "000000");

    fb_clear(&fb, 0);
    fb_rect(&fb, 0, 0, 1, 1, 1);     // 1x1
    fb_rect(&fb, 2, 0, 1, 4, 2);     // 1 wide
    fb_rect(&fb, 3, 4, 3, 1, 3);     // 1 tall
    CHECK_ROW(&fb, 0, "102000");
    CHECK_ROW(&fb, 1, "002000");
    CHECK_ROW(&fb, 3, "002000");
    CHECK_ROW(&fb, 4, "000333");

    fb_clear(&fb, 0);
    fb_rect(&fb, -2, -2, 5, 5, 4);   // clipped top-left
    CHECK_ROW(&fb, 0, "004000");
    CHECK_ROW(&fb, 1, "004000");
    CHECK_ROW(&fb, 2, "444000");
    CHECK_ROW(&fb, 3, "000000");
    fb_free(&fb);
}

static void test_fill_rect(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 6, 4));
    fb_fill_rect(&fb, 1, 1, 3, 2, 0xA);
    fb_fill_rect(&fb, 4, -3, 10, 4, 0xB);   // clipped
    CHECK_ROW(&fb, 0, "0000bb");
    CHECK_ROW(&fb, 1, "0aaa00");
    CHECK_ROW(&fb, 2, "0aaa00");
    CHECK_ROW(&fb, 3, "000000");
    fb_free(&fb);
}

static void test_rect_empty_and_extreme(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 4, 4));
    fb_rect(&fb, 1, 1, 0, 2, 1);
    fb_rect(&fb, 1, 1, 2, 0, 1);
    fb_fill_rect(&fb, 1, 1, 0, 2, 1);
    fb_fill_rect(&fb, 1, 1, 2, 0, 1);
    fb_rect(&fb, INT16_MAX, INT16_MAX, INT16_MAX, INT16_MAX, 1);
    fb_fill_rect(&fb, INT16_MAX, INT16_MAX, INT16_MAX, INT16_MAX, 1);
    fb_rect(&fb, INT16_MIN, INT16_MIN, INT16_MAX, INT16_MAX, 1);        // ends at -2
    fb_fill_rect(&fb, INT16_MIN, INT16_MIN, INT16_MAX, INT16_MAX, 1);
    CHECK(all_zero(&fb));
    fb_fill_rect(&fb, -30000, -30000, INT16_MAX, INT16_MAX, 2);         // covers all
    CHECK_ROW(&fb, 0, "2222");
    CHECK_ROW(&fb, 3, "2222");

    // Sizes are unsigned: from INT16_MIN, UINT16_MAX reaches past the screen.
    fb_clear(&fb, 0);
    fb_fill_rect(&fb, INT16_MIN, INT16_MIN, UINT16_MAX, UINT16_MAX, 3);
    CHECK_ROW(&fb, 0, "3333");
    CHECK_ROW(&fb, 3, "3333");
    fb_clear(&fb, 0);
    fb_rect(&fb, INT16_MIN, 1, UINT16_MAX, 2, 4);   // both vertical edges off-screen
    CHECK_ROW(&fb, 0, "0000");
    CHECK_ROW(&fb, 1, "4444");
    CHECK_ROW(&fb, 2, "4444");
    CHECK_ROW(&fb, 3, "0000");
    fb_free(&fb);
}

static void test_circle_small(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 5, 5));
    fb_circle(&fb, 2, 2, 0, 1);
    CHECK_ROW(&fb, 1, "00000");
    CHECK_ROW(&fb, 2, "00100");

    fb_clear(&fb, 0);
    fb_circle(&fb, 2, 2, 1, 1);
    CHECK_ROW(&fb, 0, "00000");
    CHECK_ROW(&fb, 1, "00100");
    CHECK_ROW(&fb, 2, "01010");
    CHECK_ROW(&fb, 3, "00100");

    fb_clear(&fb, 0);
    fb_circle(&fb, 2, 2, 2, 1);
    CHECK_ROW(&fb, 0, "01110");
    CHECK_ROW(&fb, 1, "10001");
    CHECK_ROW(&fb, 2, "10001");
    CHECK_ROW(&fb, 3, "10001");
    CHECK_ROW(&fb, 4, "01110");

    fb_clear(&fb, 0);
    fb_fill_circle(&fb, 2, 2, 2, 1);
    CHECK_ROW(&fb, 0, "01110");
    CHECK_ROW(&fb, 1, "11111");
    CHECK_ROW(&fb, 2, "11111");
    CHECK_ROW(&fb, 3, "11111");
    CHECK_ROW(&fb, 4, "01110");

    fb_clear(&fb, 0);
    fb_fill_circle(&fb, 2, 2, 0, 1);
    CHECK_ROW(&fb, 2, "00100");

    fb_free(&fb);
}

static void test_circle_off_screen(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 10, 10));
    fb_circle(&fb, INT16_MIN, INT16_MIN, INT16_MAX, 1);   // rightmost x = -1
    fb_fill_circle(&fb, INT16_MAX, INT16_MAX, INT16_MAX, 1); // nearest: 9600 away
    fb_fill_circle(&fb, INT16_MIN, 5, INT16_MAX, 1);
    CHECK(all_zero(&fb));

    // Center far to the left, the right edge crossing the screen at x = 5.
    fb_circle(&fb, -100, 5, 105, 1);
    CHECK(fb_get_pixel(&fb, 5, 5) == 1);
    for (int y = 0; y < 10; y++)
        for (int x = 6; x < 10; x++)
            CHECK(fb_get_pixel(&fb, (int16_t)x, (int16_t)y) == 0);

    // Radius above INT16_MAX (unsigned): the same, from the far left edge.
    fb_clear(&fb, 0);
    fb_circle(&fb, INT16_MIN, 5, 32768 + 5, 1);
    CHECK(fb_get_pixel(&fb, 5, 5) == 1);
    CHECK(fb_get_pixel(&fb, 6, 5) == 0);
    fb_clear(&fb, 0);
    fb_fill_circle(&fb, INT16_MIN, 5, UINT16_MAX, 2);   // reaches x = 32767: covers all
    CHECK(fb_get_pixel(&fb, 0, 0) == 2);
    CHECK(fb_get_pixel(&fb, 9, 9) == 2);
    fb_free(&fb);
}

static void test_polyline(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 5, 4));
    const FbPoint points[] = {{0, 0}, {3, 0}, {3, 3}, {1, 3}};
    fb_polyline(&fb, points, 0, 1);
    CHECK(all_zero(&fb));
    fb_polyline(&fb, points, 1, 1);
    CHECK_ROW(&fb, 0, "10000");
    fb_clear(&fb, 0);
    fb_polyline(&fb, points, 4, 2);   // open: no line back to (0,0)
    CHECK_ROW(&fb, 0, "22220");
    CHECK_ROW(&fb, 1, "00020");
    CHECK_ROW(&fb, 2, "00020");
    CHECK_ROW(&fb, 3, "02220");
    fb_free(&fb);
}

static void test_fill_polygon(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 7, 7));
    const FbPoint triangle[] = {{0, 0}, {6, 0}, {0, 6}};
    CHECK(fb_fill_polygon(&fb, triangle, 3, 1));
    CHECK_ROW(&fb, 0, "1111111");
    CHECK_ROW(&fb, 1, "1111110");
    CHECK_ROW(&fb, 3, "1111000");
    CHECK_ROW(&fb, 5, "1100000");
    CHECK_ROW(&fb, 6, "1000000");

    fb_clear(&fb, 0);
    CHECK(fb_fill_polygon(&fb, triangle, 0, 1));
    CHECK(all_zero(&fb));
    CHECK(fb_fill_polygon(&fb, triangle, 1, 1));
    CHECK_ROW(&fb, 0, "1000000");
    CHECK(fb_fill_polygon(&fb, triangle, 2, 2));   // degenerate: a line
    CHECK_ROW(&fb, 0, "2222222");
    CHECK_ROW(&fb, 1, "0000000");
    fb_free(&fb);
}

static void test_fill_polygon_limit(void)
{
    static FbPoint points[FB_MAX_POLYGON_POINTS + 1];
    for (int i = 0; i <= FB_MAX_POLYGON_POINTS; i++)   // a zigzag down the screen
        points[i] = (FbPoint){(int16_t)(i % 2 * 3), (int16_t)(i / 4)};
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 4, 4));
    CHECK(!fb_fill_polygon(&fb, points, FB_MAX_POLYGON_POINTS + 1, 1));
    CHECK(all_zero(&fb));
    CHECK(fb_fill_polygon(&fb, points, FB_MAX_POLYGON_POINTS, 1));
    CHECK(!all_zero(&fb));
    fb_free(&fb);
}

static void test_fill_polygon_off_screen(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 4, 4));
    const FbPoint far[] = {{INT16_MIN, INT16_MIN}, {INT16_MAX, INT16_MIN}, {INT16_MAX, -1}};
    CHECK(fb_fill_polygon(&fb, far, 3, 1));
    CHECK(all_zero(&fb));
    const FbPoint huge[] = {{INT16_MIN, INT16_MIN}, {INT16_MAX, INT16_MIN},
                            {INT16_MAX, INT16_MAX}, {INT16_MIN, INT16_MAX}};
    CHECK(fb_fill_polygon(&fb, huge, 4, 3));
    CHECK_ROW(&fb, 0, "3333");
    CHECK_ROW(&fb, 3, "3333");
    fb_free(&fb);
}

static const FbPoint star[] = {{20, 2}, {31, 37}, {2, 15}, {38, 15}, {9, 37}};
static const FbPoint concave[] = {{2, 2}, {30, 4}, {14, 14}, {36, 30}, {4, 36}, {10, 18}};

// Filled shapes cover their outline: an outline over a fill lines up.
static void test_fill_covers_outline(void)
{
    for (int r = 0; r <= 20; r++) {
        Framebuffer fill = {}, outline = {};
        CHECK(fb_init(&fill, 50, 50) && fb_init(&outline, 50, 50));
        fb_fill_circle(&fill, 24, 25, (int16_t)r, 1);
        fb_circle(&outline, 24, 25, (int16_t)r, 1);
        CHECK(covers(&fill, &outline));
        fb_free(&fill);
        fb_free(&outline);
    }
    const struct { const FbPoint *points; int count; } shapes[] = {
        {star, 5}, {concave, 6},
    };
    for (size_t i = 0; i < sizeof shapes / sizeof shapes[0]; i++) {
        Framebuffer fill = {}, outline = {};
        CHECK(fb_init(&fill, 40, 40) && fb_init(&outline, 40, 40));
        CHECK(fb_fill_polygon(&fill, shapes[i].points, shapes[i].count, 1));
        fb_polyline(&outline, shapes[i].points, shapes[i].count, 1);
        const FbPoint *p = shapes[i].points;
        int last = shapes[i].count - 1;
        fb_line(&outline, p[last].x, p[last].y, p[0].x, p[0].y, 1);
        CHECK(covers(&fill, &outline));
        fb_free(&fill);
        fb_free(&outline);
    }
}

// Dots on even x along a row, even y along a column, whichever end starts.
static void test_dotted_line(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 8, 6));
    CHECK(fb_dotted_line(&fb, 1, 0, 6, 0, 1));     // odd start: first dot at 2
    CHECK(fb_dotted_line(&fb, 6, 1, 0, 1, 2));     // reversed, even start
    CHECK(fb_dotted_line(&fb, 7, 5, 7, 1, 3));     // vertical, reversed: y 2, 4
    CHECK(fb_dotted_line(&fb, 3, 2, 3, 2, 4));     // point, odd x: nothing
    CHECK(fb_dotted_line(&fb, 4, 3, 4, 3, 5));     // point, even x
    CHECK(!fb_dotted_line(&fb, 0, 2, 2, 4, 6));    // slanted: nothing
    CHECK_ROW(&fb, 0, "00101010");
    CHECK_ROW(&fb, 1, "20202020");
    CHECK_ROW(&fb, 2, "00000003");
    CHECK_ROW(&fb, 3, "00005000");
    CHECK_ROW(&fb, 4, "00000003");
    CHECK_ROW(&fb, 5, "00000000");

    // Off-screen starts keep the parity: negative odd and even coordinates.
    fb_clear(&fb, 0);
    CHECK(fb_dotted_line(&fb, -5, 0, 20, 0, 7));
    CHECK(fb_dotted_line(&fb, 1, -6, 1, 30, 8));
    CHECK(fb_dotted_line(&fb, INT16_MIN, 5, INT16_MAX, 5, 9));
    CHECK_ROW(&fb, 0, "78707070");
    CHECK_ROW(&fb, 1, "00000000");
    CHECK_ROW(&fb, 2, "08000000");
    CHECK_ROW(&fb, 4, "08000000");
    CHECK_ROW(&fb, 5, "90909090");
    fb_free(&fb);
}

// Ace of Clubs' focus ring: rows from x, columns from y + 2, inside the rows.
static void test_dotted_rect(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 9, 7));
    fb_dotted_rect(&fb, 1, 0, 7, 7, 0xC);
    CHECK_ROW(&fb, 0, "0c0c0c0c0");
    CHECK_ROW(&fb, 1, "000000000");
    CHECK_ROW(&fb, 2, "0c00000c0");
    CHECK_ROW(&fb, 3, "000000000");
    CHECK_ROW(&fb, 4, "0c00000c0");
    CHECK_ROW(&fb, 5, "000000000");
    CHECK_ROW(&fb, 6, "0c0c0c0c0");

    fb_clear(&fb, 0);
    fb_dotted_rect(&fb, 0, 0, 4, 1, 1);    // 1 tall: one row
    fb_dotted_rect(&fb, 6, 0, 1, 6, 2);    // 1 wide: x 6 at y 0, 2, 4, 5
    fb_dotted_rect(&fb, 0, 2, 0, 3, 3);    // zero width: nothing
    fb_dotted_rect(&fb, 0, 3, 3, 2, 4);    // 2 tall: two rows, no column dots
    CHECK_ROW(&fb, 0, "101000200");
    CHECK_ROW(&fb, 1, "000000000");
    CHECK_ROW(&fb, 2, "000000200");
    CHECK_ROW(&fb, 3, "404000000");
    CHECK_ROW(&fb, 4, "404000200");
    CHECK_ROW(&fb, 5, "000000200");

    // Clipped top-left: dots still counted from the corner (-3, -3).
    fb_clear(&fb, 0);
    fb_dotted_rect(&fb, -3, -3, 7, 9, 5);
    CHECK_ROW(&fb, 0, "000000000");
    CHECK_ROW(&fb, 1, "000500000");
    CHECK_ROW(&fb, 2, "000000000");
    CHECK_ROW(&fb, 3, "000500000");
    CHECK_ROW(&fb, 5, "050500000");
    fb_free(&fb);
}

// Top and left first, then bottom and right over them: only the top-left
// corner keeps the first color.
static void test_bevel_rect(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 7, 5));
    fb_bevel_rect(&fb, 1, 1, 5, 3, 0xF, 0x8);
    CHECK_ROW(&fb, 0, "0000000");
    CHECK_ROW(&fb, 1, "0ffff80");
    CHECK_ROW(&fb, 2, "0f00080");
    CHECK_ROW(&fb, 3, "0888880");
    CHECK_ROW(&fb, 4, "0000000");

    fb_clear(&fb, 0);
    fb_bevel_rect(&fb, 0, 0, 1, 1, 1, 2);    // 1x1: the second color
    fb_bevel_rect(&fb, 2, 0, 3, 1, 1, 2);    // 1 tall: the bottom row wins
    fb_bevel_rect(&fb, 6, 0, 1, 3, 1, 2);    // 1 wide: the right column wins
    fb_bevel_rect(&fb, 0, 4, 0, 1, 1, 2);    // zero width: nothing
    CHECK_ROW(&fb, 0, "2022202");
    CHECK_ROW(&fb, 1, "0000002");
    CHECK_ROW(&fb, 2, "0000002");
    CHECK_ROW(&fb, 4, "0000000");

    fb_clear(&fb, 0);
    fb_bevel_rect(&fb, -2, -2, 5, 5, 3, 4);  // clipped: bottom and right show
    CHECK_ROW(&fb, 0, "0040000");
    CHECK_ROW(&fb, 1, "0040000");
    CHECK_ROW(&fb, 2, "4440000");
    fb_free(&fb);
}

static void test_line_reference(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 40, 40));
    for (int i = 0; i <= 8; i++) {   // a fan from the center, every octant
        int16_t d = (int16_t)(i * 4 + 2);
        fb_line(&fb, 20, 20, d, 2, (uint8_t)(i + 1));
        fb_line(&fb, 20, 20, d, 37, (uint8_t)(i + 7));
    }
    fb_line(&fb, 20, 20, 2, 20, 15);
    fb_line(&fb, 20, 20, 37, 20, 15);
    fb_line(&fb, -10, 30, 50, 39, 14);   // clipped both ends
    CHECK(reference_match(&fb, "line"));
    fb_free(&fb);
}

static void test_rect_reference(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 40, 30));
    fb_fill_rect(&fb, 3, 3, 14, 10, 4);
    fb_rect(&fb, 3, 3, 14, 10, 15);
    fb_rect(&fb, 21, 3, 15, 9, 12);
    fb_fill_rect(&fb, 6, 17, 1, 8, 8);
    fb_fill_rect(&fb, 10, 17, 9, 1, 9);
    fb_fill_rect(&fb, -5, 26, 15, 10, 3);   // clipped bottom-left
    fb_rect(&fb, 30, 16, 20, 20, 14);       // clipped bottom-right
    CHECK(reference_match(&fb, "rect"));
    fb_free(&fb);
}

static void test_circle_reference(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 60, 40));
    for (int r = 0; r <= 15; r += 3)
        fb_circle(&fb, 17, 18, (int16_t)r, (uint8_t)(r / 3 + 9));
    fb_fill_circle(&fb, 45, 12, 9, 5);
    fb_circle(&fb, 45, 12, 9, 15);
    fb_fill_circle(&fb, 50, 38, 12, 12);   // clipped
    fb_fill_circle(&fb, 33, 34, 1, 6);
    CHECK(reference_match(&fb, "circle"));
    fb_free(&fb);
}

static void test_polygon_reference(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 80, 40));
    CHECK(fb_fill_polygon(&fb, star, 5, 14));   // even-odd: empty center
    FbPoint shifted[6];
    for (int i = 0; i < 6; i++)
        shifted[i] = (FbPoint){(int16_t)(concave[i].x + 40), concave[i].y};
    CHECK(fb_fill_polygon(&fb, shifted, 6, 7));
    fb_polyline(&fb, shifted, 6, 15);
    const FbPoint clipped[] = {{60, 30}, {95, 35}, {70, 50}};
    CHECK(fb_fill_polygon(&fb, clipped, 3, 9));
    CHECK(reference_match(&fb, "polygon"));
    fb_free(&fb);
}

// A widget-library look: a raised and a sunken bevel, a focus ring inside
// the raised one, dotted separators meeting from both ends, a clipped ring.
static void test_dotted_bevel_reference(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 48, 32));
    fb_fill_rect(&fb, 0, 0, 48, 32, 7);
    fb_bevel_rect(&fb, 2, 2, 20, 12, 15, 8);     // raised
    fb_dotted_rect(&fb, 4, 4, 16, 8, 0);
    fb_bevel_rect(&fb, 26, 2, 19, 12, 8, 15);    // sunken, odd width
    fb_dotted_line(&fb, 2, 18, 23, 18, 1);
    fb_dotted_line(&fb, 45, 18, 24, 18, 4);     // lines up with the first
    fb_dotted_line(&fb, 24, 20, 24, 30, 1);
    fb_dotted_rect(&fb, 30, 21, 25, 15, 12);    // clipped right and bottom
    fb_bevel_rect(&fb, -3, 22, 10, 7, 15, 0);   // clipped left
    CHECK(reference_match(&fb, "dotted_bevel"));
    fb_free(&fb);
}

int main(void)
{
    test_clear();
    test_line_straight();
    test_line_diagonal();
    test_line_reversible();
    test_line_extremes();
    test_rect();
    test_fill_rect();
    test_rect_empty_and_extreme();
    test_circle_small();
    test_circle_off_screen();
    test_polyline();
    test_fill_polygon();
    test_fill_polygon_limit();
    test_fill_polygon_off_screen();
    test_fill_covers_outline();
    test_line_reference();
    test_rect_reference();
    test_circle_reference();
    test_polygon_reference();
    test_dotted_line();
    test_dotted_rect();
    test_bevel_rect();
    test_dotted_bevel_reference();
    return check_exit_code();
}
