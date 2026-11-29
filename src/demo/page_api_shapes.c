// API reference, shapes: line, rectangle, circle, polygon. Each panel shows
// an example call of the client library, the SPI bytes it builds (made by
// the client library at run time, so they always match the protocol) and
// the picture, with its numbers marked on it. One table of values per
// example feeds all three.
#include "api_doc.h"
#include "fortuna_client.h"
#include "gfx.h"
#include "pages.h"

#include <stdio.h>

static void line_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x0 = 24, y0 = 104, x1 = 264, y1 = 24;
    const uint8_t color = C_YELLOW;
    ex->len = fc_line(ex->bytes, sizeof ex->bytes, x0, y0, x1, y1, color);
    snprintf(ex->call, sizeof ex->call, "fc_line(b,n, %d,%d, %d,%d, %d)", x0, y0, x1, y1,
             color);
    ex->color = color;
    fb_line(fb, (int16_t)(ox + x0), (int16_t)(oy + y0), (int16_t)(ox + x1), (int16_t)(oy + y1),
            color);
    api_mark_point(fb, ox, oy, x0, y0, API_LABEL_BELOW);
    api_mark_point(fb, ox, oy, x1, y1, API_LABEL_ABOVE);
}

static void rect_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 48, y = 22;
    const uint16_t w = 160, h = 72;
    const uint8_t color = C_ORANGE;
    const bool filled = false;
    ex->len = fc_rect(ex->bytes, sizeof ex->bytes, x, y, w, h, color, filled);
    snprintf(ex->call, sizeof ex->call, "fc_rect(b,n, %d,%d, %u,%u, %d, %s)", x, y, w, h,
             color, filled ? "true" : "false");
    ex->color = color;
    fb_rect(fb, (int16_t)(ox + x), (int16_t)(oy + y), w, h, color);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    api_dimension_h(fb, ox, oy, x, y + h + 8, w, "w", API_LABEL_ON);
    api_dimension_v(fb, ox, oy, x + w + 6, y, h, "h");
}

static void circle_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 120, y = 66;
    const uint16_t r = 50;
    const uint8_t color = C_SKY;
    const bool filled = true;
    ex->len = fc_circle(ex->bytes, sizeof ex->bytes, x, y, r, color, filled);
    snprintf(ex->call, sizeof ex->call, "fc_circle(b,n, %d,%d, %u, %d, %s)", x, y, r, color,
             filled ? "true" : "false");
    ex->color = color;
    fb_fill_circle(fb, (int16_t)(ox + x), (int16_t)(oy + y), r, color);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_BELOW);
    api_dimension_h(fb, ox, oy, x, y, r, "r", API_LABEL_ABOVE);
}

// A five-pointed star drawn point by point: the even-odd rule leaves the
// middle empty.
static void polygon_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    static const FcPoint star[] = {
        { 140, 6 }, { 172, 106 }, { 88, 44 }, { 192, 44 }, { 108, 106 },
    };
    const uint16_t count = sizeof star / sizeof star[0];
    const uint8_t color = C_RED;
    const bool filled = true;
    ex->len = fc_polyline(ex->bytes, sizeof ex->bytes, star, count, color, filled);
    snprintf(ex->call, sizeof ex->call, "fc_polyline(b,n, star, %u, %d, %s)", count, color,
             filled ? "true" : "false");
    ex->color = color;
    FbPoint points[sizeof star / sizeof star[0]];
    for (int i = 0; i < count; i++)
        points[i] = (FbPoint){ (int16_t)(ox + star[i].x), (int16_t)(oy + star[i].y) };
    fb_fill_polygon(fb, points, count, color);
    for (int i = 0; i < count; i++) {
        char label[4];
        snprintf(label, sizeof label, "%d", i);
        api_mark_label(fb, ox, oy, star[i].x, star[i].y, label,
                       star[i].y < 60 ? API_LABEL_ABOVE : API_LABEL_BELOW);
    }
}

static const ApiEntry entries[] = {
    { 0x24, "Line", "both ends drawn", line_example },
    { 0x27, "Rectangle", "corner, width, height", rect_example },
    { 0x26, "Circle", "center, radius", circle_example },
    { 0x25, "Polygon", "even-odd, up to 256 points", polygon_example },
};

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    if (full)
        api_draw_page(fb, "SHAPES", entries, (int)(sizeof entries / sizeof entries[0]));
}

const DemoPage page_api_shapes = { "API: shapes", FB_RES_640X480, false, draw, nullptr };
