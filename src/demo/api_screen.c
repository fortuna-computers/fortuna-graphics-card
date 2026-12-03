// API reference, the screen: swap buffers, FPS overlay, scroll.
#include "api_doc.h"
#include "api_funcs.h"
#include "fortuna_client.h"
#include "gfx.h"

#include <stdio.h>

static void arrow(Framebuffer *fb, int x0, int x1, int y)
{
    fb_hline(fb, (int16_t)x0, (int16_t)y, (int16_t)(x1 - x0 + 1), C_WHITE);
    fb_line(fb, (int16_t)(x1 - 4), (int16_t)(y - 4), (int16_t)x1, (int16_t)y, C_WHITE);
    fb_line(fb, (int16_t)(x1 - 4), (int16_t)(y + 4), (int16_t)x1, (int16_t)y, C_WHITE);
}

static void swap_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_swap(ex->bytes, sizeof ex->bytes);
    snprintf(ex->call, sizeof ex->call, "fc_swap(buf, max);");
    api_field(ex, "swap", 1);
}

const ApiFunc api_fc_swap = {
    "fc_swap", 0x2C, "Swap buffers",
    "int fc_swap(uint8_t *buf, size_t max);",
    { "Double buffer: shows what was drawn at the next VSync, so there",
      "is no tearing; later commands wait for it. Single buffer: only waits." },
    { },
    swap_example, false, false, nullptr,
};

static void fps_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_show_fps(ex->bytes, sizeof ex->bytes, true);
    snprintf(ex->call, sizeof ex->call, "fc_show_fps(buf, max, true);");
    api_field(ex, "FPS", 1);
    api_field(ex, "on", 1);
}

const ApiFunc api_fc_show_fps = {
    "fc_show_fps", 0x2D, "Show FPS",
    "int fc_show_fps(uint8_t *buf, size_t max, bool on);",
    { "\"60 FPS\" in the top-right corner: swaps in the last second, drawn",
      "over the picture without touching it. Off at start." },
    { { "on", "true shows it, false hides it" } },
    fps_example, false, false, nullptr,
};

static void scroll_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t dx = 0, dy = 16;
    const uint8_t color = C_NAVY;
    ex->len = fc_scroll(ex->bytes, sizeof ex->bytes, dx, dy, color);
    snprintf(ex->call, sizeof ex->call, "fc_scroll(buf, max, %d, %d, %d);", dx, dy, color);
    api_field(ex, "scroll", 1);
    api_field(ex, "dx", 2);
    api_field(ex, "dy", 2);
    api_field(ex, "color", 1);
    static const char *const lines[] = { "line 1", "line 2", "line 3", "line 4" };
    const Font *f = gfx_fortuna();
    // Before, and after: everything up 16 rows, navy comes in below.
    for (int side = 0; side < 2; side++) {
        int x = ox + 16 + side * 150;
        fb_rect(fb, (int16_t)x, (int16_t)(oy + 8), 100, 66, C_SKY);
        for (int i = side; i < 4; i++)
            gfx_text(fb, x + 6, oy + 10 + (i - side) * 16, f, C_WHITE, lines[i]);
        if (side == 1)
            fb_fill_rect(fb, (int16_t)(x + 1), (int16_t)(oy + 57), 98, 16, color);
    }
    arrow(fb, ox + 122, ox + 160, oy + 40);
    api_label(fb, ox, oy, 16, 80, "before");
    api_label(fb, ox, oy, 166, 80, "after");
}

const ApiFunc api_fc_scroll = {
    "fc_scroll", 0x2E, "Scroll",
    "int fc_scroll(uint8_t *buf, size_t max, int16_t dx, int16_t dy, uint8_t color);",
    { "Moves the whole screen's contents; what comes in is filled with",
      "color. Vertical scrolling is the fastest; horizontal is slower,",
      "an odd dx slower still." },
    { { "dx", "> 0 moves left, < 0 right" }, { "dy", "> 0 moves up, < 0 down" },
      { "color", "for the area that comes in" } },
    scroll_example, true, false, nullptr,
};
