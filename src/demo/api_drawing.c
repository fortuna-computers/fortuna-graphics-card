// API reference, drawing (0x20-0x27, 0x2F-0x31): clear, pixels, line,
// polyline, circle, rectangle, dotted line, dotted rectangle, bevel. One table of values per example feeds the call, the
// bytes (built by the client library) and the picture.
#include "api_doc.h"
#include "api_funcs.h"
#include "fortuna_client.h"
#include "gfx.h"

#include <stdio.h>

// A ring around a pixel, which alone is hard to see.
static void ring(Framebuffer *fb, int ox, int oy, int x, int y, uint8_t color)
{
    fb_circle(fb, (int16_t)(ox + x), (int16_t)(oy + y), 5, color);
}

static void xy_fields(ApiExample *ex, const char *x, const char *y)
{
    api_field(ex, x, 2);
    api_field(ex, y, 2);
}

// ---- Clear --------------------------------------------------------------------

static void clear_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const uint8_t color = C_BLUE;
    ex->len = fc_clear(ex->bytes, sizeof ex->bytes, color);
    snprintf(ex->call, sizeof ex->call, "fc_clear(buf, max, %d);", color);
    api_field(ex, "clear", 1);
    api_field(ex, "color", 1);
    fb_fill_rect(fb, (int16_t)(ox + 1), (int16_t)(oy + 1), API_BOX_W - 1, API_BOX_H - 1, color);
    api_label(fb, ox, oy, 90, 54, "the whole screen");
}

const ApiFunc api_fc_clear = {
    "fc_clear", 0x20, "Clear",
    "int fc_clear(uint8_t *buf, size_t max, uint8_t color);",
    { "Fills the whole screen (the buffer being drawn, with double", "buffering) with one color." },
    { { "color", "palette index 0-15" } },
    clear_example, true, false, nullptr,
};

// ---- Pixel --------------------------------------------------------------------

static void pixel_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 72, y = 60;
    const uint8_t color = C_YELLOW;
    ex->len = fc_pixel(ex->bytes, sizeof ex->bytes, x, y, color);
    snprintf(ex->call, sizeof ex->call, "fc_pixel(buf, max, %d, %d, %d);", x, y, color);
    api_field(ex, "pixel", 1);
    xy_fields(ex, "x", "y");
    api_field(ex, "color", 1);
    fb_set_pixel(fb, (int16_t)(ox + x), (int16_t)(oy + y), color);
    ring(fb, ox, oy, x, y, C_BLUE);
    api_label(fb, ox, oy, x - 24, y + 9, "(72,60)");
    // The same pixel, 10 times bigger, among its neighbors.
    const int zx = 176, zy = 20, z = 10;
    for (int i = 0; i <= 8; i++) {
        fb_line(fb, (int16_t)(ox + zx + i * z), (int16_t)(oy + zy), (int16_t)(ox + zx + i * z),
                (int16_t)(oy + zy + 8 * z), C_BLUE);
        fb_hline(fb, (int16_t)(ox + zx), (int16_t)(oy + zy + i * z), 8 * z + 1, C_BLUE);
    }
    fb_fill_rect(fb, (int16_t)(ox + zx + 4 * z + 1), (int16_t)(oy + zy + 4 * z + 1), z - 1, z - 1,
                 color);
    fb_line(fb, (int16_t)(ox + x + 5), (int16_t)(oy + y - 3), (int16_t)(ox + zx - 2),
            (int16_t)(oy + zy + 4 * z + 4), C_BLUE);
}

const ApiFunc api_fc_pixel = {
    "fc_pixel", 0x21, "Pixel",
    "int fc_pixel(uint8_t *buf, size_t max, int16_t x, int16_t y, uint8_t color);",
    { "Sets one pixel. (0, 0) is the top-left corner; a pixel", "off the screen is skipped." },
    { { "x, y", "the pixel" }, { "color", "palette index 0-15" } },
    pixel_example, true, false, nullptr,
};

// ---- Pixels, one color --------------------------------------------------------

static void pixels_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    // The Big Dipper.
    static const FcPoint stars[] = {
        { 30, 40 }, { 76, 34 }, { 112, 46 }, { 150, 62 }, { 160, 98 }, { 224, 104 },
    };
    const uint16_t count = sizeof stars / sizeof stars[0];
    const uint8_t color = C_WHITE;
    ex->len = fc_pixels(ex->bytes, sizeof ex->bytes, stars, count, color);
    snprintf(ex->call, sizeof ex->call, "fc_pixels(buf, max, stars, %u, %d);", count, color);
    api_field(ex, "pixels", 1);
    api_field(ex, "count", 2);
    api_field(ex, "color", 1);
    static const char *const xs[] = { "x0", "x1", "x2", "x3", "x4", "x5" };
    static const char *const ys[] = { "y0", "y1", "y2", "y3", "y4", "y5" };
    for (int i = 0; i < count; i++) {
        xy_fields(ex, xs[i], ys[i]);
        fb_set_pixel(fb, (int16_t)(ox + stars[i].x), (int16_t)(oy + stars[i].y), color);
        ring(fb, ox, oy, stars[i].x, stars[i].y, C_BLUE);
        char label[4];
        snprintf(label, sizeof label, "%d", i);
        api_label(fb, ox, oy, stars[i].x - 3, stars[i].y - 22, label);
    }
}

const ApiFunc api_fc_pixels = {
    "fc_pixels", 0x22, "Pixels, same color",
    "int fc_pixels(uint8_t *buf, size_t max, const FcPoint *points, uint16_t count, "
    "uint8_t color);",
    { "Sets many pixels of one color in one command: 4 bytes per", "pixel instead of 6." },
    { { "points", "array of {x, y}" }, { "count", "how many" },
      { "color", "palette index 0-15" } },
    pixels_example, true, false, nullptr,
};

// ---- Pixels, each its color ---------------------------------------------------

static void colored_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    static const FcPixel dots[] = {
        { 40, 60, C_RED }, { 90, 60, C_ORANGE }, { 140, 60, C_YELLOW },
        { 190, 60, C_LIME }, { 240, 60, C_SKY },
    };
    const uint16_t count = sizeof dots / sizeof dots[0];
    ex->len = fc_pixels_colored(ex->bytes, sizeof ex->bytes, dots, count);
    snprintf(ex->call, sizeof ex->call, "fc_pixels_colored(buf, max, dots, %u);", count);
    api_field(ex, "pixels", 1);
    api_field(ex, "count", 2);
    static const char *const xs[] = { "x0", "x1", "x2", "x3", "x4" };
    static const char *const ys[] = { "y0", "y1", "y2", "y3", "y4" };
    static const char *const cs[] = { "c0", "c1", "c2", "c3", "c4" };
    for (int i = 0; i < count; i++) {
        xy_fields(ex, xs[i], ys[i]);
        api_field(ex, cs[i], 1);
        fb_set_pixel(fb, (int16_t)(ox + dots[i].x), (int16_t)(oy + dots[i].y), dots[i].color);
        ring(fb, ox, oy, dots[i].x, dots[i].y, dots[i].color);
        char label[8];
        snprintf(label, sizeof label, "c=%d", dots[i].color);
        api_label(fb, ox, oy, dots[i].x - 14, dots[i].y + 9, label);
    }
}

const ApiFunc api_fc_pixels_colored = {
    "fc_pixels_colored", 0x23, "Pixels, different colors",
    "int fc_pixels_colored(uint8_t *buf, size_t max, const FcPixel *pixels, uint16_t count);",
    { "Sets many pixels, each with its own color: 5 bytes per pixel." },
    { { "pixels", "array of {x, y, color}" }, { "count", "how many" } },
    colored_example, true, false, nullptr,
};

// ---- Line ---------------------------------------------------------------------

static void line_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x0 = 24, y0 = 104, x1 = 264, y1 = 24;
    const uint8_t color = C_YELLOW;
    ex->len = fc_line(ex->bytes, sizeof ex->bytes, x0, y0, x1, y1, color);
    snprintf(ex->call, sizeof ex->call, "fc_line(buf, max, %d, %d, %d, %d, %d);", x0, y0, x1,
             y1, color);
    api_field(ex, "line", 1);
    xy_fields(ex, "x0", "y0");
    xy_fields(ex, "x1", "y1");
    api_field(ex, "color", 1);
    fb_line(fb, (int16_t)(ox + x0), (int16_t)(oy + y0), (int16_t)(ox + x1), (int16_t)(oy + y1),
            color);
    api_mark_point(fb, ox, oy, x0, y0, API_LABEL_BELOW);
    api_mark_point(fb, ox, oy, x1, y1, API_LABEL_ABOVE);
}

const ApiFunc api_fc_line = {
    "fc_line", 0x24, "Line",
    "int fc_line(uint8_t *buf, size_t max, int16_t x0, int16_t y0, int16_t x1, int16_t y1, "
    "uint8_t color);",
    { "A straight line from (x0, y0) to (x1, y1), both ends drawn.",
      "Ends may be off the screen: the card clips." },
    { { "x0, y0", "start" }, { "x1, y1", "end" }, { "color", "palette index 0-15" } },
    line_example, true, false, nullptr,
};

// ---- Polyline / polygon -------------------------------------------------------

static void polygon_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    // A five-pointed star point by point: the even-odd rule leaves the
    // middle empty.
    static const FcPoint star[] = {
        { 140, 6 }, { 172, 106 }, { 88, 44 }, { 192, 44 }, { 108, 106 },
    };
    const uint16_t count = sizeof star / sizeof star[0];
    const uint8_t color = C_RED;
    const bool filled = true;
    ex->len = fc_polyline(ex->bytes, sizeof ex->bytes, star, count, color, filled);
    snprintf(ex->call, sizeof ex->call, "fc_polyline(buf, max, star, %u, %d, %s);", count,
             color, filled ? "true" : "false");
    api_field(ex, "polyline", 1);
    api_field(ex, "count", 2);
    api_field(ex, "color", 1);
    api_field(ex, "filled", 1);
    static const char *const xs[] = { "x0", "x1", "x2", "x3", "x4" };
    static const char *const ys[] = { "y0", "y1", "y2", "y3", "y4" };
    FbPoint points[sizeof star / sizeof star[0]];
    for (int i = 0; i < count; i++) {
        xy_fields(ex, xs[i], ys[i]);
        points[i] = (FbPoint){ (int16_t)(ox + star[i].x), (int16_t)(oy + star[i].y) };
    }
    fb_fill_polygon(fb, points, count, color);
    for (int i = 0; i < count; i++) {
        char label[4];
        snprintf(label, sizeof label, "%d", i);
        api_mark_label(fb, ox, oy, star[i].x, star[i].y, label,
                       star[i].y < 60 ? API_LABEL_ABOVE : API_LABEL_BELOW);
    }
}

const ApiFunc api_fc_polyline = {
    "fc_polyline", 0x25, "Polyline / polygon",
    "int fc_polyline(uint8_t *buf, size_t max, const FcPoint *points, uint16_t count, "
    "uint8_t color, bool filled);",
    { "Lines joining the points in order. Filled: a polygon, closed",
      "automatically, inside by the even-odd rule (at most 256 points)." },
    { { "points", "array of {x, y}" }, { "count", "how many" },
      { "color", "palette index 0-15" }, { "filled", "false: outline only" } },
    polygon_example, true, false, nullptr,
};

// ---- Circle -------------------------------------------------------------------

static void circle_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 120, y = 66;
    const uint16_t r = 50;
    const uint8_t color = C_SKY;
    const bool filled = true;
    ex->len = fc_circle(ex->bytes, sizeof ex->bytes, x, y, r, color, filled);
    snprintf(ex->call, sizeof ex->call, "fc_circle(buf, max, %d, %d, %u, %d, %s);", x, y, r,
             color, filled ? "true" : "false");
    api_field(ex, "circle", 1);
    xy_fields(ex, "x", "y");
    api_field(ex, "radius", 2);
    api_field(ex, "color", 1);
    api_field(ex, "filled", 1);
    fb_fill_circle(fb, (int16_t)(ox + x), (int16_t)(oy + y), r, color);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_BELOW);
    api_dimension_h(fb, ox, oy, x, y, r, "r", API_LABEL_ABOVE);
}

const ApiFunc api_fc_circle = {
    "fc_circle", 0x26, "Circle",
    "int fc_circle(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t radius, "
    "uint8_t color, bool filled);",
    { "A circle around (x, y); radius 0 draws one pixel. In 640x240",
      "pixels are twice as tall as wide, so it looks like an ellipse." },
    { { "x, y", "center" }, { "radius", "in pixels" }, { "color", "palette index 0-15" },
      { "filled", "false: outline only" } },
    circle_example, true, false, nullptr,
};

// ---- Rectangle ----------------------------------------------------------------

static void rect_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 48, y = 22;
    const uint16_t w = 160, h = 72;
    const uint8_t color = C_ORANGE;
    const bool filled = false;
    ex->len = fc_rect(ex->bytes, sizeof ex->bytes, x, y, w, h, color, filled);
    snprintf(ex->call, sizeof ex->call, "fc_rect(buf, max, %d, %d, %u, %u, %d, %s);", x, y, w,
             h, color, filled ? "true" : "false");
    api_field(ex, "rect", 1);
    xy_fields(ex, "x", "y");
    api_field(ex, "width", 2);
    api_field(ex, "height", 2);
    api_field(ex, "color", 1);
    api_field(ex, "filled", 1);
    fb_rect(fb, (int16_t)(ox + x), (int16_t)(oy + y), w, h, color);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    api_dimension_h(fb, ox, oy, x, y + h + 8, w, "w", API_LABEL_ON);
    api_dimension_v(fb, ox, oy, x + w + 6, y, h, "h");
}

const ApiFunc api_fc_rect = {
    "fc_rect", 0x27, "Rectangle",
    "int fc_rect(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t width, "
    "uint16_t height, uint8_t color, bool filled);",
    { "A rectangle with its top-left corner at (x, y). Width or height", "0 draws nothing." },
    { { "x, y", "top-left corner" }, { "width", "in pixels" }, { "height", "in pixels" },
      { "color", "palette index 0-15" }, { "filled", "false: outline only" } },
    rect_example, true, false, nullptr,
};

// ---- Dotted line --------------------------------------------------------------

static void dotted_line_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x0 = 24, y0 = 60, x1 = 264, y1 = 60;
    const uint8_t color = C_WHITE;
    ex->len = fc_dotted_line(ex->bytes, sizeof ex->bytes, x0, y0, x1, y1, color);
    snprintf(ex->call, sizeof ex->call, "fc_dotted_line(buf, max, %d, %d, %d, %d, %d);", x0, y0,
             x1, y1, color);
    api_field(ex, "dotted line", 1);
    api_field(ex, "x0", 2);
    api_field(ex, "y0", 2);
    api_field(ex, "x1", 2);
    api_field(ex, "y1", 2);
    api_field(ex, "color", 1);
    fb_dotted_line(fb, (int16_t)(ox + x0), (int16_t)(oy + y0), (int16_t)(ox + x1),
                   (int16_t)(oy + y1), color);
    fb_dotted_line(fb, (int16_t)(ox + 144), (int16_t)(oy + 66), (int16_t)(ox + 144),
                   (int16_t)(oy + 106), C_YELLOW);   // a second one, lined up
    api_mark_point(fb, ox, oy, x0, y0, API_LABEL_ABOVE);
    api_mark_point(fb, ox, oy, x1, y1, API_LABEL_ABOVE);
}

const ApiFunc api_fc_dotted_line = {
    "fc_dotted_line", 0x2F, "Dotted line",
    "int fc_dotted_line(uint8_t *buf, size_t max, int16_t x0, int16_t y0, int16_t x1, "
    "int16_t y1, uint8_t color);",
    { "Every other pixel of a horizontal or vertical line: those whose",
      "x (or y) is even, so dotted lines line up. A slanted line is",
      "ignored. For separators, and focus rings drawn line by line." },
    { { "x0, y0", "start" }, { "x1, y1", "end: same x or same y" },
      { "color", "palette index 0-15" } },
    dotted_line_example, true, false, nullptr,
};

// ---- Dotted rectangle -----------------------------------------------------------

static void dotted_rect_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 48, y = 22;
    const uint16_t w = 160, h = 72;
    const uint8_t color = C_WHITE;
    ex->len = fc_dotted_rect(ex->bytes, sizeof ex->bytes, x, y, w, h, color);
    snprintf(ex->call, sizeof ex->call, "fc_dotted_rect(buf, max, %d, %d, %u, %u, %d);", x, y, w,
             h, color);
    api_field(ex, "dotted rect", 1);
    api_field(ex, "x", 2);
    api_field(ex, "y", 2);
    api_field(ex, "width", 2);
    api_field(ex, "height", 2);
    api_field(ex, "color", 1);
    fb_dotted_rect(fb, (int16_t)(ox + x), (int16_t)(oy + y), w, h, color);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    api_dimension_h(fb, ox, oy, x, y + h + 8, w, "w", API_LABEL_ON);
    api_dimension_v(fb, ox, oy, x + w + 6, y, h, "h");
}

const ApiFunc api_fc_dotted_rect = {
    "fc_dotted_rect", 0x30, "Dotted rectangle",
    "int fc_dotted_rect(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t width, "
    "uint16_t height, uint8_t color);",
    { "A focus ring: every other pixel of a rectangle's border. Top",
      "and bottom rows at x, x+2, ...; the sides at y+2, y+4, ...",
      "between them. One command instead of a list of dots." },
    { { "x, y", "top-left corner" }, { "width", "in pixels" }, { "height", "in pixels" },
      { "color", "palette index 0-15" } },
    dotted_rect_example, true, false, nullptr,
};

// ---- Bevel rectangle ------------------------------------------------------------

static void bevel_rect_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 48, y = 22;
    const uint16_t w = 160, h = 72;
    const uint8_t light = C_WHITE, dark = C_RED;
    ex->len = fc_bevel_rect(ex->bytes, sizeof ex->bytes, x, y, w, h, light, dark);
    snprintf(ex->call, sizeof ex->call, "fc_bevel_rect(buf, max, %d, %d, %u, %u, %d, %d);", x, y,
             w, h, light, dark);
    api_field(ex, "bevel rect", 1);
    api_field(ex, "x", 2);
    api_field(ex, "y", 2);
    api_field(ex, "width", 2);
    api_field(ex, "height", 2);
    api_field(ex, "top-left", 1);
    api_field(ex, "bottom-right", 1);
    fb_fill_rect(fb, (int16_t)(ox + x), (int16_t)(oy + y), w, h, C_SKY);
    fb_bevel_rect(fb, (int16_t)(ox + x), (int16_t)(oy + y), w, h, light, dark);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    api_dimension_h(fb, ox, oy, x, y + h + 8, w, "w", API_LABEL_ON);
    api_dimension_v(fb, ox, oy, x + w + 6, y, h, "h");
}

const ApiFunc api_fc_bevel_rect = {
    "fc_bevel_rect", 0x31, "Bevel rectangle",
    "int fc_bevel_rect(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t width, "
    "uint16_t height, uint8_t top_left, uint8_t bottom_right);",
    { "A button's edge in one command: top row and left column in",
      "top_left, bottom row and right column in bottom_right. Light",
      "then dark looks raised; swap them for sunken." },
    { { "x, y", "top-left corner" }, { "width", "in pixels" }, { "height", "in pixels" },
      { "top_left", "top row, left column" }, { "bottom_right", "bottom row, right column" } },
    bevel_rect_example, true, false, nullptr,
};
