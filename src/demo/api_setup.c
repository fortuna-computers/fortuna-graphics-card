// API reference, setup: the info query and the mode switch.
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
      "20 bytes) in the bytes the card sends back: feed them to",
      "fc_parser_feed, which fills an FcInfo." },
    { },
    info_example, true, false,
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
    // The three resolutions at 1/8 scale, 640x240 with its tall pixels.
    static const struct {
        int w, h;
        const char *name;
    } boxes[] = { { 80, 60, "0: 640x480" }, { 80, 30, "1: 640x240" }, { 40, 30, "2: 320x240" } };
    for (int i = 0; i < 3; i++) {
        int x = 8 + i * 96;
        fb_rect(fb, (int16_t)(ox + x), (int16_t)(oy + 8), (uint16_t)boxes[i].w,
                (uint16_t)boxes[i].h, i == (int)res ? C_YELLOW : C_SKY);
        api_label(fb, ox, oy, x, 72, boxes[i].name);
    }
    api_label(fb, ox, oy, 8, 96, "the three, 1/8 size");
}

const ApiFunc api_fc_mode_switch = {
    "fc_mode_switch", 0x01, "Mode switch",
    "int fc_mode_switch(uint8_t *buf, size_t max, FcMode mode, FcResolution resolution);",
    { "Picks the resolution and one or two buffers, and clears the screen",
      "and every uploaded image and font. A mode that doesn't fit in memory",
      "is rejected (the card keeps its mode): check with fc_info." },
    { { "mode", "FC_MODE_SINGLE (draw on screen), FC_MODE_DOUBLE (draw, then fc_swap), "
                "FC_MODE_TERMINAL" },
      { "resolution", "FC_RESOLUTION_640X480, _640X240 (tall pixels), _320X240" } },
    mode_example, true, false,
};
