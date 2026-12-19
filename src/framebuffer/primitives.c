// Drawing primitives, all built on fb_set_pixel and fb_hline. Loops are
// bounded by the clip's view (drawing coordinates).
//
// Coordinates computed from int16_t inputs (x + w, cx + r, ...) can leave the
// int16_t range, and casting them back would wrap them onto the screen. So
// the work here is done in int, and plot/span clip before narrowing.
#include "framebuffer.h"

#include <stdint.h>
#include <stdlib.h>

static void plot(Framebuffer *fb, int x, int y, uint8_t color)
{
    if (fb_inside(fb, x, y))
        fb_set_pixel(fb, (int16_t)x, (int16_t)y, color);
}

// Pixels x0..x1 (inclusive) of row y.
static void span(Framebuffer *fb, int x0, int x1, int y, uint8_t color)
{
    const FbRect *v = &fb->clip.view;
    if (y < v->top || y >= v->bottom)
        return;
    if (x0 < v->left)
        x0 = v->left;
    if (x1 >= v->right)
        x1 = v->right - 1;
    if (x0 > x1)
        return;
    fb_hline(fb, (int16_t)x0, (int16_t)y, (int16_t)(x1 - x0 + 1), color);
}

static int max_int(int a, int b) { return a > b ? a : b; }
static int min_int(int a, int b) { return a < b ? a : b; }

void fb_clear(Framebuffer *fb, uint8_t color)
{
    // Row by row (not one memset) so the padding nibble of odd widths stays 0.
    const FbRect *v = &fb->clip.view;
    for (int y = v->top; y < v->bottom; y++)
        fb_hline(fb, v->left, (int16_t)y, (int16_t)(v->right - v->left), color);
}

void fb_line(Framebuffer *fb, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color)
{
    if (y0 == y1) {
        span(fb, min_int(x0, x1), max_int(x0, x1), y0, color);
        return;
    }
    // Bresenham picks different pixels on ties depending on direction, so
    // always walk the same way: a line and its reverse draw the same pixels.
    if (y0 > y1) {
        int16_t t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
    }
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 - y0);
    int err = dx + dy;
    int x = x0, y = y0;
    for (;;) {
        plot(fb, x, y, color);
        if (x == x1 && y == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y++;
        }
    }
}

void fb_rect(Framebuffer *fb, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t color)
{
    if (w == 0 || h == 0)
        return;
    int right = x + w - 1, bottom = y + h - 1;
    span(fb, x, right, y, color);
    span(fb, x, right, bottom, color);
    int last = min_int(bottom - 1, fb->clip.view.bottom - 1);
    for (int row = max_int(y + 1, fb->clip.view.top); row <= last; row++) {
        plot(fb, x, row, color);
        plot(fb, right, row, color);
    }
}

void fb_fill_rect(Framebuffer *fb, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t color)
{
    if (w == 0 || h == 0)
        return;
    int last = min_int(y + h - 1, fb->clip.view.bottom - 1);
    for (int row = max_int(y, fb->clip.view.top); row <= last; row++)
        span(fb, x, x + w - 1, row, color);
}

// Midpoint circle walk over one octant: (x, y) runs from (r, 0) to the
// diagonal. Calls draw(fb, cx, cy, x, y, color) for each step.
typedef void CircleStep(Framebuffer *fb, int cx, int cy, int x, int y, uint8_t color);

static void circle_walk(Framebuffer *fb, int cx, int cy, int r, uint8_t color, CircleStep *step)
{
    int x = r, y = 0, d = 1 - r;
    while (x >= y) {
        step(fb, cx, cy, x, y, color);
        y++;
        if (d < 0) {
            d += 2 * y + 1;
        } else {
            x--;
            d += 2 * (y - x) + 1;
        }
    }
}

static void circle_points(Framebuffer *fb, int cx, int cy, int x, int y, uint8_t color)
{
    plot(fb, cx + x, cy + y, color);
    plot(fb, cx - x, cy + y, color);
    plot(fb, cx + x, cy - y, color);
    plot(fb, cx - x, cy - y, color);
    plot(fb, cx + y, cy + x, color);
    plot(fb, cx - y, cy + x, color);
    plot(fb, cx + y, cy - x, color);
    plot(fb, cx - y, cy - x, color);
}

// Spans between the same points circle_points plots, so the fill covers the
// outline exactly.
static void circle_spans(Framebuffer *fb, int cx, int cy, int x, int y, uint8_t color)
{
    span(fb, cx - x, cx + x, cy + y, color);
    span(fb, cx - x, cx + x, cy - y, color);
    span(fb, cx - y, cx + y, cy + x, color);
    span(fb, cx - y, cx + y, cy - x, color);
}

void fb_circle(Framebuffer *fb, int16_t cx, int16_t cy, uint16_t r, uint8_t color)
{
    circle_walk(fb, cx, cy, r, color, circle_points);
}

void fb_fill_circle(Framebuffer *fb, int16_t cx, int16_t cy, uint16_t r, uint8_t color)
{
    circle_walk(fb, cx, cy, r, color, circle_spans);
}

void fb_polyline(Framebuffer *fb, const FbPoint *points, int count, uint8_t color)
{
    if (count == 1)
        plot(fb, points[0].x, points[0].y, color);
    for (int i = 1; i < count; i++)
        fb_line(fb, points[i - 1].x, points[i - 1].y, points[i].x, points[i].y, color);
}

// a / b rounded to the nearest integer (halves up), for b > 0.
static int div_round(int64_t a, int64_t b)
{
    int64_t n = 2 * a + b, d = 2 * b;
    int64_t q = n / d;
    if (n % d != 0 && n < 0)
        q--;   // floor, not truncation toward zero
    return (int)q;
}

// x where the edge a-b crosses row y, if it does. Half-open in y (the lower
// end counts, the upper does not), so a vertex shared by two edges is counted
// once when the outline passes through it and twice or never at a peak.
static bool edge_crossing(FbPoint a, FbPoint b, int y, int *x)
{
    if (a.y == b.y)
        return false;
    if (a.y > b.y) {
        FbPoint t = a; a = b; b = t;
    }
    if (y < a.y || y >= b.y)
        return false;
    *x = a.x + div_round((int64_t)(y - a.y) * (b.x - a.x), b.y - a.y);
    return true;
}

bool fb_fill_polygon(Framebuffer *fb, const FbPoint *points, int count, uint8_t color)
{
    static int crossings[FB_MAX_POLYGON_POINTS];
    if (count > FB_MAX_POLYGON_POINTS)
        return false;
    if (count <= 0)
        return true;

    int top = points[0].y, bottom = points[0].y;
    for (int i = 1; i < count; i++) {
        top = min_int(top, points[i].y);
        bottom = max_int(bottom, points[i].y);
    }
    top = max_int(top, fb->clip.view.top);
    bottom = min_int(bottom, fb->clip.view.bottom - 1);

    for (int y = top; y <= bottom; y++) {
        int n = 0;
        for (int i = 0; i < count; i++) {
            int x;
            if (edge_crossing(points[i], points[(i + 1) % count], y, &x)) {
                int j = n++;   // insertion sort as we go
                for (; j > 0 && crossings[j - 1] > x; j--)
                    crossings[j] = crossings[j - 1];
                crossings[j] = x;
            }
        }
        for (int i = 0; i + 1 < n; i += 2)   // even-odd: inside between pairs
            span(fb, crossings[i], crossings[i + 1], y, color);
    }

    // The outline makes the fill cover exactly the pixels fb_polyline would.
    fb_polyline(fb, points, count, color);
    if (count > 2)
        fb_line(fb, points[count - 1].x, points[count - 1].y, points[0].x, points[0].y, color);
    return true;
}

// First dot at or after limit, for dots at first, first + 2, ...
static int next_dot(int first, int limit)
{
    return first >= limit ? first : first + ((limit - first + 1) & ~1);
}

// Dots x0, x0 + 2, ... up to x1 (inclusive) of row y.
static void dotted_row(Framebuffer *fb, int x0, int x1, int y, uint8_t color)
{
    const FbRect *v = &fb->clip.view;
    if (y < v->top || y >= v->bottom)
        return;
    int last = min_int(x1, v->right - 1);
    for (int x = next_dot(x0, v->left); x <= last; x += 2)
        fb_set_pixel(fb, (int16_t)x, (int16_t)y, color);
}

// Dots y0, y0 + 2, ... up to y1 (inclusive) of column x.
static void dotted_column(Framebuffer *fb, int x, int y0, int y1, uint8_t color)
{
    const FbRect *v = &fb->clip.view;
    if (x < v->left || x >= v->right)
        return;
    int last = min_int(y1, v->bottom - 1);
    for (int y = next_dot(y0, v->top); y <= last; y += 2)
        fb_set_pixel(fb, (int16_t)x, (int16_t)y, color);
}

static int even_at_or_after(int n) { return n + (n & 1); }

bool fb_dotted_line(Framebuffer *fb, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color)
{
    if (y0 == y1) {
        dotted_row(fb, even_at_or_after(min_int(x0, x1)), max_int(x0, x1), y0, color);
        return true;
    }
    if (x0 != x1)
        return false;
    dotted_column(fb, x0, even_at_or_after(min_int(y0, y1)), max_int(y0, y1), color);
    return true;
}

void fb_dotted_rect(Framebuffer *fb, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t color)
{
    if (w == 0 || h == 0)
        return;
    int right = x + w - 1, bottom = y + h - 1;
    dotted_row(fb, x, right, y, color);
    if (bottom != y)
        dotted_row(fb, x, right, bottom, color);
    dotted_column(fb, x, y + 2, bottom - 1, color);
    if (right != x)
        dotted_column(fb, right, y + 2, bottom - 1, color);
}

// Top, left, bottom, right in that order: the top-right and bottom-left
// corners end up in the second color.
void fb_bevel_rect(Framebuffer *fb, int16_t x, int16_t y, uint16_t w, uint16_t h,
                   uint8_t top_left, uint8_t bottom_right)
{
    if (w == 0 || h == 0)
        return;
    int right = x + w - 1, bottom = y + h - 1;
    int first = max_int(y, fb->clip.view.top);
    int last = min_int(bottom, fb->clip.view.bottom - 1);
    span(fb, x, right, y, top_left);
    for (int row = first; row <= last; row++)
        plot(fb, x, row, top_left);
    span(fb, x, right, bottom, bottom_right);
    for (int row = first; row <= last; row++)
        plot(fb, right, row, bottom_right);
}
