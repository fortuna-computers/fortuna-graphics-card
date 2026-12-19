// API reference, the screen: swap buffers, FPS overlay, scroll, double-buffered
// windows and frame events.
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
      "is no tearing; later commands wait for it. Single buffer: only waits.",
      "GUI mode: only waits (windows swap with fc_swap_window)." },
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
      "an odd dx slower still. GUI mode: the target part, within the",
      "clip; what came from covered parts is filled and exposed." },
    { { "dx", "> 0 moves left, < 0 right" }, { "dy", "> 0 moves up, < 0 down" },
      { "color", "for the area that comes in" } },
    scroll_example, true, false, nullptr,
};

static void double_buffer_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_double_buffer(ex->bytes, sizeof ex->bytes, 2, true);
    snprintf(ex->call, sizeof ex->call, "fc_double_buffer(buf, max, 2, true);");
    api_field(ex, "dbl buf", 1);
    api_field(ex, "id", 2);
    api_field(ex, "on", 1);
}

const ApiFunc api_fc_double_buffer = {
    "fc_double_buffer", 0x9B, "Double buffer",
    "int fc_double_buffer(uint8_t *buf, size_t max, uint16_t id, bool on);",
    { "GUI mode: a back buffer for a window's client area, drawn into",
      "until fc_swap_window shows it. The card repaints the client from",
      "it: no Exposes, except one whole when made (on, resize). Memory:",
      "2 x (w + 1) / 2 x h bytes of the upload memory; if short, refused." },
    { { "id", "the window (0 = the root)" },
      { "on", "true makes the buffers, false frees them (the picture stays)" } },
    double_buffer_example, false, false, nullptr,
};

static void swap_window_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_swap_window(ex->bytes, sizeof ex->bytes, 2);
    snprintf(ex->call, sizeof ex->call, "fc_swap_window(buf, max, 2);");
    api_field(ex, "swap win", 1);
    api_field(ex, "id", 2);
}

const ApiFunc api_fc_swap_window = {
    "fc_swap_window", 0x9C, "Swap window",
    "int fc_swap_window(uint8_t *buf, size_t max, uint16_t id);",
    { "GUI mode: at the next VSync the window's back buffer is shown,",
      "copied ahead of the video (no tearing); later commands wait for",
      "it, as after fc_swap. The new back buffer holds the frame before",
      "last. A single-buffered window: only waits." },
    { { "id", "a window with fc_double_buffer on" } },
    swap_window_example, false, false, nullptr,
};

static void frame_events_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_frame_events(ex->bytes, sizeof ex->bytes, 0, true);
    snprintf(ex->call, sizeof ex->call, "fc_frame_events(buf, max, 0, true);");
    api_field(ex, "frames", 1);
    api_field(ex, "window", 2);
    api_field(ex, "on", 1);
}

const ApiFunc api_fc_frame_events = {
    "fc_frame_events", 0x9D, "Frame events",
    "int fc_frame_events(uint8_t *buf, size_t max, uint16_t window, bool on);",
    { "A \"frame shown\" event after each swap of the window, with the",
      "VSync it showed at: pace a game at 60 fps without an echo, and",
      "see missed VSyncs. Off at start." },
    { { "window", "0 in graphics mode: fc_swap's" }, { "on", "true sends them, false stops" } },
    frame_events_example, false, false, nullptr,
};
