// API reference, the card: info query, mouse-motion events, the pointer and
// defragmenting the upload memory.
#include "api_doc.h"
#include "fortuna_client.h"
#include "gfx.h"
#include "pages.h"

#include <stdio.h>

static void info_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_info(ex->bytes, sizeof ex->bytes);
    snprintf(ex->call, sizeof ex->call, "fc_info(b,n)");
    ex->color = C_CYAN;
    static const char *const fields[] = {
        "answer: info event (3), 20 bytes",
        "protocol version, mode, resolution",
        "memory: total, available, largest",
        "resolutions, single and double",
        "keyboard, mouse, output, SPI clock",
        "read it with fc_parser_feed",
    };
    for (int i = 0; i < 6; i++)
        api_label(fb, ox, oy, 8, 6 + i * 19, fields[i]);
}

static void motion_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const bool on = true;
    ex->len = fc_motion_events(ex->bytes, sizeof ex->bytes, on);
    snprintf(ex->call, sizeof ex->call, "fc_motion_events(b,n, %s)", on ? "true" : "false");
    ex->color = C_WHITE;
    // A mouse path, one event per dot.
    int px = 0, py = 0;
    for (int i = 0; i <= 8; i++) {
        int x = 20 + i * 30, y = 80 - gfx_sin(i * 20) * 50 / 127;
        if (i > 0)
            fb_line(fb, (int16_t)(ox + px), (int16_t)(oy + py), (int16_t)(ox + x),
                    (int16_t)(oy + y), C_BLUE);
        fb_fill_rect(fb, (int16_t)(ox + x - 1), (int16_t)(oy + y - 1), 3, 3, C_WHITE);
        px = x;
        py = y;
    }
    api_label(fb, ox, oy, 8, 92, "each move: x, y, dx, dy, buttons");
    api_label(fb, ox, oy, 8, 106, "clicks are always sent");
}

static void pointer_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const bool show = true;
    ex->len = fc_pointer(ex->bytes, sizeof ex->bytes, show);
    snprintf(ex->call, sizeof ex->call, "fc_pointer(b,n, %s)", show ? "true" : "false");
    ex->color = C_WHITE;
    static const FcPoint arrow[] = {
        { 0, 0 }, { 0, 34 }, { 9, 26 }, { 16, 40 }, { 22, 37 }, { 15, 24 }, { 26, 24 },
    };
    const int ax = 40, ay = 20;
    FbPoint p[7];
    for (int i = 0; i < 7; i++)
        p[i] = (FbPoint){ (int16_t)(ox + ax + arrow[i].x), (int16_t)(oy + ay + arrow[i].y) };
    fb_fill_polygon(fb, p, 7, C_WHITE);
    fb_polyline(fb, p, 7, C_BLACK);
    api_mark_point(fb, ox, oy, ax, ay, API_LABEL_LEFT);
    api_label(fb, ox, oy, 96, 20, "the card moves it");
    api_label(fb, ox, oy, 96, 36, "with the mouse, drawn");
    api_label(fb, ox, oy, 96, 52, "over the picture");
    api_label(fb, ox, oy, 96, 76, "false hides it");
}

static void defragment_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_defragment(ex->bytes, sizeof ex->bytes);
    snprintf(ex->call, sizeof ex->call, "fc_defragment(b,n)");
    ex->color = C_ORANGE;
    // Upload memory before and after: used blocks, free gaps.
    static const struct {
        int x, w;
        uint8_t color;
    } blocks[] = { { 0, 40, C_GREEN }, { 64, 30, C_VIOLET }, { 130, 50, C_GREEN }, { 214, 24, C_ORANGE } };
    const int bar_w = 260;
    for (int row = 0; row < 2; row++) {
        int y = oy + 20 + row * 46;
        fb_rect(fb, (int16_t)(ox + 8), (int16_t)y, bar_w, 20, C_SKY);
        int packed = 0;
        for (int i = 0; i < 4; i++) {
            int x = row == 0 ? blocks[i].x : packed;
            fb_fill_rect(fb, (int16_t)(ox + 9 + x), (int16_t)(y + 1), (uint16_t)blocks[i].w, 18,
                         blocks[i].color);
            packed += blocks[i].w;
        }
    }
    api_label(fb, ox, oy, 8, 2, "before: free space in pieces");
    api_label(fb, ox, oy, 8, 48, "after: one free block");
    api_label(fb, ox, oy, 8, 90, "slots keep their numbers");
}

static const ApiEntry entries[] = {
    { 0x00, "Info", "what the card has", info_example },
    { 0xF1, "Motion events", "off at start", motion_example },
    { 0xF2, "Pointer", "show or hide", pointer_example },
    { 0xF4, "Defragment", "compact the uploads", defragment_example },
};

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    if (full)
        api_draw_page(fb, "CARD", entries, (int)(sizeof entries / sizeof entries[0]));
}

const DemoPage page_api_card = { "API: card", FB_RES_640X480, false, draw, nullptr };
