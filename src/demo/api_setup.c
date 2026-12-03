// API reference, setup: the info query, the mode switch and the aspect ratio.
#include "api_doc.h"
#include "api_funcs.h"
#include "fortuna_client.h"
#include "gfx.h"

#include <stdio.h>

static void info_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_info(ex->bytes, sizeof ex->bytes);
    snprintf(ex->call, sizeof ex->call, "fc_info(buf, max);");
    api_field(ex, "info", 1);
    static const char *const fields[] = {
        "The card answers with an info event:",
        "protocol version, mode, resolution,",
        "memory: total, available, largest block,",
        "resolutions (single, double buffer),",
        "keyboard, mouse, output, max SPI clock",
    };
    for (int i = 0; i < 5; i++)
        api_label(fb, ox, oy, 6, 6 + i * 22, fields[i]);
}

const ApiFunc api_fc_info = {
    "fc_info", 0x00, "Info query",
    "int fc_info(uint8_t *buf, size_t max);",
    { "Asks the card what it is and has. The answer is an event (type 3,",
      "22 bytes) in the bytes the card sends back: feed them to",
      "fc_parser_feed, which fills an FcInfo." },
    { },
    info_example, true, false, nullptr,
};

static void mode_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const FcMode mode = FC_MODE_DOUBLE;
    const FcResolution res = FC_RESOLUTION_320X240;
    ex->len = fc_mode_switch(ex->bytes, sizeof ex->bytes, mode, res);
    snprintf(ex->call, sizeof ex->call,
             "fc_mode_switch(buf, max, FC_MODE_DOUBLE, FC_RESOLUTION_320X240);");
    api_field(ex, "mode", 1);
    api_field(ex, "mode<<4 | resolution", 1);
    // The six resolutions, by framebuffer size at 1/10 scale: 4:3 on top, 16:9 below.
    static const struct {
        int w, h;
        const char *name;
    } boxes[] = {
        { 64, 48, "0 640x480" }, { 64, 24, "1 640x240" }, { 32, 24, "2 320x240" },
        { 85, 48, "3 848x480" }, { 85, 24, "4 848x240" }, { 42, 24, "5 424x240" },
    };
    for (int i = 0; i < 6; i++) {
        int x = 4 + i % 3 * 96, y = 2 + i / 3 * 62;
        fb_rect(fb, (int16_t)(ox + x), (int16_t)(oy + y), (uint16_t)boxes[i].w,
                (uint16_t)boxes[i].h, i == (int)res ? C_YELLOW : i < 3 ? C_SKY : C_LIME);
        api_label(fb, ox, oy, x, y + 49, boxes[i].name);
    }
}

const ApiFunc api_fc_mode_switch = {
    "fc_mode_switch", 0x01, "Mode switch",
    "int fc_mode_switch(uint8_t *buf, size_t max, FcMode mode, FcResolution resolution);",
    { "Picks the resolution and one or two buffers, and clears the screen",
      "and every uploaded image and font. A mode that doesn't fit in memory",
      "is rejected (the card keeps its mode): check with fc_info.",
      "3-5 need a 16:9 monitor (fc_aspect_ratio)." },
    { { "mode", "FC_MODE_SINGLE (draw on screen), FC_MODE_DOUBLE (draw, then fc_swap), "
                "FC_MODE_TERMINAL (resolution ignored: the setup menu's is used)" },
      { "resolution", "FC_RESOLUTION_640X480, _640X240 (tall pixels), _320X240; "
                      "16:9: _848X480, _848X240, _424X240" } },
    mode_example, true, false, nullptr,
};

static void aspect_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_aspect_ratio(ex->bytes, sizeof ex->bytes, FC_ASPECT_16_9);
    snprintf(ex->call, sizeof ex->call, "fc_aspect_ratio(buf, max, FC_ASPECT_16_9);");
    api_field(ex, "aspect", 1);
    // A 16:9 monitor at 1/8 scale: the 848x480 signal, and 640x480 on it
    // with the black pillar bars.
    fb_fill_rect(fb, (int16_t)(ox + 8), (int16_t)(oy + 8), 106, 60, C_LIME);
    api_label(fb, ox, oy, 8, 72, "3: 848x480");
    fb_rect(fb, (int16_t)(ox + 150), (int16_t)(oy + 8), 106, 60, C_WHITE);
    fb_fill_rect(fb, (int16_t)(ox + 163), (int16_t)(oy + 9), 80, 58, C_SKY);
    api_label(fb, ox, oy, 150, 72, "0: 640x480, bars");
    api_label(fb, ox, oy, 8, 96, "a 16:9 monitor, 1/8 size");
}

const ApiFunc api_fc_aspect_ratio = {
    "fc_aspect_ratio", 0x02, "Monitor aspect ratio",
    "int fc_aspect_ratio(uint8_t *buf, size_t max, FcAspect aspect);",
    { "Tells the card the monitor's shape, until it resets (the setup",
      "menu's saved value is the default). 16:9 adds resolutions 3-5 and",
      "shows 0-2 with black bars left and right. 4:3 is refused while a",
      "16:9 resolution shows. The screen's contents stay." },
    { { "aspect", "FC_ASPECT_4_3 (640x480 signal), FC_ASPECT_16_9 (848x480 signal)" } },
    aspect_example, true, false, nullptr,
};
