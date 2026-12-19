// API reference, the card: mouse-motion events, the pointer, defragment,
// echo, screenshots and the demo.
#include "api_doc.h"
#include "api_funcs.h"
#include "fortuna_client.h"
#include "gfx.h"

#include <stdio.h>

static void motion_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_motion_events(ex->bytes, sizeof ex->bytes, 0, true);
    snprintf(ex->call, sizeof ex->call, "fc_motion_events(buf, max, 0, true);");
    api_field(ex, "motion", 1);
    api_field(ex, "window", 2);
    api_field(ex, "on", 1);
}

const ApiFunc api_fc_motion_events = {
    "fc_motion_events", 0x96, "Mouse-motion events",
    "int fc_motion_events(uint8_t *buf, size_t max, uint16_t window, bool on);",
    { "Sends an event on every mouse move over a window: position,",
      "movement, buttons held. Off at start; button events always come." },
    { { "window", "0 in graphics mode: the screen" }, { "on", "true sends them, false stops" } },
    motion_example, false, false, nullptr,
};

static void pointer_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_pointer(ex->bytes, sizeof ex->bytes, false);
    snprintf(ex->call, sizeof ex->call, "fc_pointer(buf, max, false);");
    api_field(ex, "pointer", 1);
    api_field(ex, "show", 1);
}

const ApiFunc api_fc_pointer = {
    "fc_pointer", 0xF2, "Mouse pointer",
    "int fc_pointer(uint8_t *buf, size_t max, bool show);",
    { "Shows or hides the mouse pointer, which the card moves by itself",
      "and draws over the picture. Shown whenever a mouse is connected." },
    { { "show", "false hides it, also across mouse hot-plug and graphics mode switches; "
                "switching to terminal mode shows it again" } },
    pointer_example, false, false, nullptr,
};

static void defragment_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_defragment(ex->bytes, sizeof ex->bytes);
    snprintf(ex->call, sizeof ex->call, "fc_defragment(buf, max);");
    api_field(ex, "defrag", 1);
    // Upload memory before and after: used blocks, free gaps.
    static const struct {
        int x, w;
        uint8_t color;
    } blocks[] = { { 0, 40, C_GREEN }, { 64, 30, C_VIOLET }, { 130, 50, C_GREEN },
                   { 214, 24, C_ORANGE } };
    for (int row = 0; row < 2; row++) {
        int y = oy + 22 + row * 50;
        fb_rect(fb, (int16_t)(ox + 8), (int16_t)y, 260, 20, C_SKY);
        int packed = 0;
        for (int i = 0; i < 4; i++) {
            int x = row == 0 ? blocks[i].x : packed;
            fb_fill_rect(fb, (int16_t)(ox + 9 + x), (int16_t)(y + 1), (uint16_t)blocks[i].w, 18,
                         blocks[i].color);
            packed += blocks[i].w;
        }
    }
    api_label(fb, ox, oy, 8, 4, "before: free space in pieces");
    api_label(fb, ox, oy, 8, 54, "after: one free block");
}

const ApiFunc api_fc_defragment = {
    "fc_defragment", 0xF4, "Defragment",
    "int fc_defragment(uint8_t *buf, size_t max);",
    { "Packs the uploaded images and fonts together so the free memory",
      "becomes one block; slots keep their numbers. Worth it when an",
      "upload doesn't fit in the largest free block (see fc_info)." },
    { },
    defragment_example, true, false, nullptr,
};

static void echo_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_echo(ex->bytes, sizeof ex->bytes, 0x5A);
    snprintf(ex->call, sizeof ex->call, "fc_echo(buf, max, 0x5A);");
    api_field(ex, "echo", 1);
    api_field(ex, "byte", 1);
}

const ApiFunc api_fc_echo = {
    "fc_echo", 0xF3, "Echo",
    "int fc_echo(uint8_t *buf, size_t max, uint8_t byte);",
    { "The card sends the byte back as an echo event, after the events",
      "queued before it: a host checks the command stream is in sync." },
    { { "byte", "any value; it comes back in ev.echo" } },
    echo_example, false, false, nullptr,
};

static void screenshot_start_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_screenshot_start(ex->bytes, sizeof ex->bytes, 160, 120, 320, 240);
    snprintf(ex->call, sizeof ex->call, "fc_screenshot_start(buf, max, 160, 120, 320, 240);");
    api_field(ex, "shot", 1);
    api_field(ex, "x", 2);
    api_field(ex, "y", 2);
    api_field(ex, "width", 2);
    api_field(ex, "height", 2);
    // The 640x480 screen at 1/4 size, the captured rectangle filled.
    fb_rect(fb, (int16_t)(ox + 8), (int16_t)(oy + 1), 160, 120, C_WHITE);
    fb_fill_rect(fb, (int16_t)(ox + 48), (int16_t)(oy + 31), 80, 60, C_SKY);
    api_label(fb, ox, oy, 176, 4, "the screen,");
    api_label(fb, ox, oy, 176, 20, "1/4 size");
    api_label(fb, ox, oy, 176, 48, "captured:");
    api_label(fb, ox, oy, 176, 64, "320x240");
    api_label(fb, ox, oy, 176, 80, "at 160,120");
}

const ApiFunc api_fc_screenshot_start = {
    "fc_screenshot_start", 0x03, "Screenshot start",
    "int fc_screenshot_start(uint8_t *buf, size_t max, uint16_t x, uint16_t y, "
    "uint16_t w, uint16_t h);",
    { "Captures the screen as shown (no pointer, no FPS) as an FVB file,",
      "RLE or raw, whichever is smaller; nothing comes back yet: ask for",
      "it with fc_screenshot_next. A start restarts a capture; a mode",
      "switch drops it. Graphics and GUI modes." },
    { { "x, y", "top-left corner on the screen" },
      { "w, h", "size, clipped to the screen; all four 0 = the whole screen" } },
    screenshot_start_example, true, false, nullptr,
};

static void screenshot_next_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_screenshot_next(ex->bytes, sizeof ex->bytes);
    snprintf(ex->call, sizeof ex->call, "fc_screenshot_next(buf, max);");
    api_field(ex, "next", 1);
}

const ApiFunc api_fc_screenshot_next = {
    "fc_screenshot_next", 0x04, "Screenshot next",
    "int fc_screenshot_next(uint8_t *buf, size_t max);",
    { "The card answers with one screenshot chunk event: the next 240",
      "bytes of the file at most. Ask again until a chunk is the last;",
      "events still come in between. With no capture running: an empty",
      "last chunk. Rows are read as they go: later ones may be newer." },
    { },
    screenshot_next_example, false, false, nullptr,
};

static void demo_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_demo(ex->bytes, sizeof ex->bytes);
    snprintf(ex->call, sizeof ex->call, "fc_demo(buf, max);");
    api_field(ex, "demo", 1);
}

const ApiFunc api_fc_demo = {
    "fc_demo", 0xF0, "Demo",
    "int fc_demo(uint8_t *buf, size_t max);",
    { "Starts this demo, until the card is reset. The card then ignores",
      "the host and sends no events. GPIO10 low at power-on does it too." },
    { },
    demo_example, false, false, nullptr,
};
