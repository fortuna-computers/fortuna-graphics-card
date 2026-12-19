#include "draw_commands.h"

#include "bytes.h"
#include "frames.h"
#include "gui/windows.h"

#include <stdio.h>

void cmd_clear(Framebuffer *fb, const uint8_t *params)
{
    fb_clear(fb, params[0]);
}

void cmd_pixel(Framebuffer *fb, const uint8_t *params)
{
    fb_set_pixel(fb, get_i16(&params[0]), get_i16(&params[2]), params[4]);
}

// ---- Lists: the dispatcher calls start, then one item at a time ---------

// Color shared by the items of the list being drawn (pixels, polyline).
static uint8_t list_color;

void cmd_pixels(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    list_color = params[2];
}

void cmd_pixels_item(Framebuffer *fb, const uint8_t *item)
{
    fb_set_pixel(fb, get_i16(&item[0]), get_i16(&item[2]), list_color);
}

void cmd_pixels_colored(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    (void)params;
}

void cmd_pixels_colored_item(Framebuffer *fb, const uint8_t *item)
{
    fb_set_pixel(fb, get_i16(&item[0]), get_i16(&item[2]), item[4]);
}

// An open polyline is drawn segment by segment as its points arrive; a
// filled polygon needs every point first, so they are collected here.
static struct {
    bool filled;
    uint16_t count;    // points announced by the command
    uint16_t seen;     // points received so far
    FbPoint last;      // open polyline: the previous point
    FbPoint points[FB_MAX_POLYGON_POINTS];   // filled polygon
} poly;

void cmd_polyline(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    poly.count = get_u16(&params[0]);
    list_color = params[2];
    poly.filled = params[3] != 0;
    poly.seen = 0;
    if (poly.filled && poly.count > FB_MAX_POLYGON_POINTS)
        fprintf(stderr, "comm: filled polygon with %u points, max is %d; not drawn\n",
                poly.count, FB_MAX_POLYGON_POINTS);
}

void cmd_polyline_item(Framebuffer *fb, const uint8_t *item)
{
    FbPoint p = { get_i16(&item[0]), get_i16(&item[2]) };
    if (!poly.filled) {
        if (poly.seen == 0)
            fb_set_pixel(fb, p.x, p.y, list_color);
        else
            fb_line(fb, poly.last.x, poly.last.y, p.x, p.y, list_color);
        poly.last = p;
    } else if (poly.seen < FB_MAX_POLYGON_POINTS) {
        poly.points[poly.seen] = p;
    }
    poly.seen++;
}

void cmd_polyline_end(Framebuffer *fb)
{
    if (poly.filled && poly.count <= FB_MAX_POLYGON_POINTS)
        fb_fill_polygon(fb, poly.points, poly.count, list_color);
}

// ---- Shapes -----------------------------------------------------------------

void cmd_line(Framebuffer *fb, const uint8_t *params)
{
    fb_line(fb, get_i16(&params[0]), get_i16(&params[2]), get_i16(&params[4]),
            get_i16(&params[6]), params[8]);
}

void cmd_circle(Framebuffer *fb, const uint8_t *params)
{
    int16_t x = get_i16(&params[0]);
    int16_t y = get_i16(&params[2]);
    uint16_t r = get_u16(&params[4]);
    uint8_t color = params[6];
    if (params[7] != 0)
        fb_fill_circle(fb, x, y, r, color);
    else
        fb_circle(fb, x, y, r, color);
}

void cmd_rect(Framebuffer *fb, const uint8_t *params)
{
    int16_t x = get_i16(&params[0]);
    int16_t y = get_i16(&params[2]);
    uint16_t w = get_u16(&params[4]);
    uint16_t h = get_u16(&params[6]);
    uint8_t color = params[8];
    if (params[9] != 0)
        fb_fill_rect(fb, x, y, w, h, color);
    else
        fb_rect(fb, x, y, w, h, color);
}

// A slanted dotted line is dropped (protocol.md), logged so the host's bug shows.
void cmd_dotted_line(Framebuffer *fb, const uint8_t *params)
{
    int16_t x0 = get_i16(&params[0]), y0 = get_i16(&params[2]);
    int16_t x1 = get_i16(&params[4]), y1 = get_i16(&params[6]);
    if (!fb_dotted_line(fb, x0, y0, x1, y1, params[8]))
        fprintf(stderr, "comm: dotted line (%d,%d)-(%d,%d) ignored: neither horizontal nor vertical\n",
                x0, y0, x1, y1);
}

void cmd_dotted_rect(Framebuffer *fb, const uint8_t *params)
{
    fb_dotted_rect(fb, get_i16(&params[0]), get_i16(&params[2]), get_u16(&params[4]),
                   get_u16(&params[6]), params[8]);
}

void cmd_bevel_rect(Framebuffer *fb, const uint8_t *params)
{
    fb_bevel_rect(fb, get_i16(&params[0]), get_i16(&params[2]), get_u16(&params[4]),
                  get_u16(&params[6]), params[8], params[9]);
}

// The flip happens at the next VSync; the dispatcher holds the following
// commands until then (fb_swap_pending). In GUI mode it only waits for the
// VSync (windows swap with 0x9C) and sends no "frame shown".
void cmd_swap(Framebuffer *fb, const uint8_t *params)
{
    (void)params;
    if (gui_active())
        fb_request_swap(fb);
    else
        frames_swap(fb, false, 0);
}

// In GUI mode fb is the target's (gui_target_fb); the window table scrolls
// the target part.
void cmd_scroll(Framebuffer *fb, const uint8_t *params)
{
    int16_t dx = get_i16(&params[0]), dy = get_i16(&params[2]);
    if (gui_active())
        gui_scroll(dx, dy, params[4]);
    else
        fb_scroll(fb, dx, dy, params[4]);
}
