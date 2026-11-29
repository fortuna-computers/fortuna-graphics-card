// API reference, the screen: mode switch, swap buffers, FPS overlay,
// scroll. Their pictures are diagrams.
#include "api_doc.h"
#include "fortuna_client.h"
#include "gfx.h"
#include "pages.h"

#include <stdio.h>

static void arrow_right(Framebuffer *fb, int x0, int x1, int y, uint8_t color)
{
    fb_hline(fb, (int16_t)x0, (int16_t)y, (int16_t)(x1 - x0 + 1), color);
    fb_line(fb, (int16_t)(x1 - 4), (int16_t)(y - 4), (int16_t)x1, (int16_t)y, color);
    fb_line(fb, (int16_t)(x1 - 4), (int16_t)(y + 4), (int16_t)x1, (int16_t)y, color);
}

static void mode_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const FcMode mode = FC_MODE_DOUBLE;
    const FcResolution res = FC_RESOLUTION_320X240;
    ex->len = fc_mode_switch(ex->bytes, sizeof ex->bytes, mode, res);
    snprintf(ex->call, sizeof ex->call, "fc_mode_switch(b,n, %d, %d)", mode, res);
    ex->color = C_SKY;
    // The three resolutions at 1/8 scale, 640x240 with its tall pixels.
    static const struct {
        int w, h;
        const char *name;
    } res_boxes[] = { { 80, 60, "0: 640x480" }, { 80, 30, "1: 640x240" }, { 40, 30, "2: 320x240" } };
    for (int i = 0; i < 3; i++) {
        int x = 8 + i * 96;
        fb_rect(fb, (int16_t)(ox + x), (int16_t)(oy + 8), (uint16_t)res_boxes[i].w,
                (uint16_t)res_boxes[i].h, i == (int)res ? C_YELLOW : C_SKY);
        api_label(fb, ox, oy, x, 72, res_boxes[i].name);
    }
    api_label(fb, ox, oy, 8, 90, "mode: 0 terminal, 1 single buffer,");
    api_label(fb, ox, oy, 8, 106, "2 double buffer; clears the screen");
}

static void swap_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_swap(ex->bytes, sizeof ex->bytes);
    snprintf(ex->call, sizeof ex->call, "fc_swap(b,n)");
    ex->color = C_LIME;
    fb_rect(fb, (int16_t)(ox + 16), (int16_t)(oy + 16), 80, 56, C_LIME);
    fb_fill_circle(fb, (int16_t)(ox + 56), (int16_t)(oy + 44), 16, C_LIME);
    api_label(fb, ox, oy, 16, 76, "drawn");
    arrow_right(fb, ox + 104, ox + 172, oy + 44, C_WHITE);
    api_label(fb, ox, oy, 110, 26, "at VSync");
    fb_rect(fb, (int16_t)(ox + 184), (int16_t)(oy + 16), 80, 56, C_WHITE);
    fb_fill_circle(fb, (int16_t)(ox + 224), (int16_t)(oy + 44), 16, C_LIME);
    api_label(fb, ox, oy, 184, 76, "shown");
    api_label(fb, ox, oy, 8, 100, "later commands wait for the swap");
}

static void fps_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const bool on = true;
    ex->len = fc_show_fps(ex->bytes, sizeof ex->bytes, on);
    snprintf(ex->call, sizeof ex->call, "fc_show_fps(b,n, %s)", on ? "true" : "false");
    ex->color = C_WHITE;
    fb_rect(fb, (int16_t)(ox + 16), (int16_t)(oy + 8), 200, 84, C_SKY);
    gfx_text_bg(fb, ox + 16 + 200 - 50, oy + 9, gfx_fortuna(), C_WHITE, C_BLACK, "60 FPS");
    api_label(fb, ox, oy, 24, 40, "swaps in the last second,");
    api_label(fb, ox, oy, 24, 56, "over the picture, which");
    api_label(fb, ox, oy, 24, 72, "stays untouched");
}

static void scroll_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t dx = 0, dy = 16;
    const uint8_t color = C_NAVY;
    ex->len = fc_scroll(ex->bytes, sizeof ex->bytes, dx, dy, color);
    snprintf(ex->call, sizeof ex->call, "fc_scroll(b,n, %d,%d, %d)", dx, dy, color);
    ex->color = color;
    static const char *const lines[] = { "line 1", "line 2", "line 3", "line 4" };
    const Font *f = gfx_fortuna();
    // Before, and after: everything moves up 16 rows, navy comes in below.
    for (int side = 0; side < 2; side++) {
        int x = ox + 16 + side * 150;
        fb_rect(fb, (int16_t)x, (int16_t)(oy + 8), 100, 66, C_SKY);
        for (int i = side; i < 4; i++)
            gfx_text(fb, x + 6, oy + 10 + (i - side) * 16, f, C_WHITE, lines[i]);
        if (side == 1)
            fb_fill_rect(fb, (int16_t)(x + 1), (int16_t)(oy + 57), 98, 16, color);
    }
    arrow_right(fb, ox + 122, ox + 160, oy + 40, C_WHITE);
    api_label(fb, ox, oy, 8, 80, "dy > 0 moves up, dx > 0 left;");
    api_label(fb, ox, oy, 8, 96, "vertical is the fastest");
}

static const ApiEntry entries[] = {
    { 0x01, "Mode switch", "resolution, buffers", mode_example },
    { 0x2C, "Swap buffers", "no tearing", swap_example },
    { 0x2D, "Show FPS", "an overlay, top right", fps_example },
    { 0x2E, "Scroll", "the whole screen", scroll_example },
};

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    if (full)
        api_draw_page(fb, "SCREEN", entries, (int)(sizeof entries / sizeof entries[0]));
}

const DemoPage page_api_screen = { "API: screen", FB_RES_640X480, false, draw, nullptr };
