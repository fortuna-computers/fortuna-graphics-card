// API reference, the card: mouse-motion events, the pointer, defragment and
// the demo.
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
