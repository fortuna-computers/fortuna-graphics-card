// GUI: the built-in host. A small window manager running on the card that
// talks to it only through the protocol, as a host on SPI would: it builds
// its commands with the client library, runs them with comm_local_send, and
// reads the events back from the event stream (gui.md § Demo).
//
// Task 17.2: GUI mode and the root. The WM switches to GUI mode, paints its
// desktop on the root whenever the root is exposed (the card filled it with
// black first), and keeps a clock in the menu bar. Windows come with the
// next tasks.
#include "comm/comm_local.h"
#include "fortuna_client.h"
#include "gfx.h"
#include "output/output.h"
#include "pages.h"

#include <stdio.h>
#include <string.h>

enum {
    WIDTH = 640,
    MENU_HEIGHT = 20,
    DESK_BOTTOM = 480 - DEMO_FOOTER_HEIGHT,   // the demo's footer is below
    DOT_STEP = 8,
    CLOCK_RIGHT = WIDTH - 10,
    CLOCK_WIDTH = 12 * 7,                     // "Up 99:59:59" and a space, 7 px each
    PANEL_X = 120,
    PANEL_Y = 150,
    PANEL_W = 400,
    PANEL_H = 168,
};

static struct {
    FcParser parser;
    unsigned exposes;    // Expose events for the root since the page was entered
    FcExpose last;       // the last one
    char clock[16];      // as last painted
} host;

// ---- Commands, run on the card at once ---------------------------------------

static void run(const uint8_t *bytes, int n)
{
    if (n < 0) {
        fprintf(stderr, "demo: GUI host: command too large for its buffer\n");
        return;
    }
    comm_local_send(bytes, (size_t)n);
}

static void rect(int x, int y, int w, int h, uint8_t color, bool filled)
{
    uint8_t b[16];
    run(b, fc_rect(b, sizeof b, (int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h, color, filled));
}

static void text(int x, int y, uint8_t fg, uint8_t bg, const char *s)
{
    uint8_t b[96];
    run(b, fc_text(b, sizeof b, (int16_t)x, (int16_t)y, FC_FONT_FORTUNA, fg, bg, s,
                   (uint16_t)strlen(s)));
}

// One row of the desktop's dots: a single pixel-list command.
static void dot_row(int y)
{
    FcPoint dots[WIDTH / DOT_STEP];
    uint16_t n = 0;
    for (int x = 4; x < WIDTH; x += DOT_STEP)
        dots[n++] = (FcPoint){ (int16_t)x, (int16_t)y };
    uint8_t b[5 + 4 * (WIDTH / DOT_STEP)];
    run(b, fc_pixels(b, sizeof b, dots, n, C_GREEN));
}

// ---- The desktop ---------------------------------------------------------------

// "Up 1:02:03", time since the card started (60 VSyncs a second).
static void clock_text(char *out, size_t size)
{
    uint32_t s = output_vsync_count() / 60;
    snprintf(out, size, "Up %u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60),
             (unsigned)(s % 60));
}

static void paint_clock(void)
{
    rect(CLOCK_RIGHT - CLOCK_WIDTH, 0, CLOCK_WIDTH, MENU_HEIGHT - 1, C_WHITE, true);
    text(CLOCK_RIGHT - 7 * (int)strlen(host.clock), 3, C_BLACK, FC_TRANSPARENT, host.clock);
}

static void paint_panel(void)
{
    rect(PANEL_X + 4, PANEL_Y + 4, PANEL_W, PANEL_H, C_BLACK, true);   // shadow
    rect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, C_WHITE, true);
    rect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, C_BLACK, false);
    static const char *const lines[] = {
        "This desktop is drawn by a window manager",
        "running on the card. It talks to the card",
        "only through the protocol, like a host on",
        "SPI: commands in, events out.",
        "",
        "It paints the desktop each time the card",
        "exposes the root. Windows come next.",
    };
    int x = PANEL_X + 16, y = PANEL_Y + 12;
    text(x, y, C_NAVY, FC_TRANSPARENT, "GUI mode");
    y += 22;
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++, y += 16)
        text(x, y, C_BLACK, FC_TRANSPARENT, lines[i]);
    char status[64];
    snprintf(status, sizeof status, "Root exposed %u time%s, last %d,%d %ux%u", host.exposes,
             host.exposes == 1 ? "" : "s", host.last.x, host.last.y, host.last.w, host.last.h);
    text(x, y + 6, C_BLUE, FC_TRANSPARENT, status);
}

// The whole desktop, back to front.
static void paint_desktop(void)
{
    rect(0, MENU_HEIGHT, WIDTH, DESK_BOTTOM - MENU_HEIGHT, C_DARK_GREEN, true);
    for (int y = MENU_HEIGHT + 4; y < DESK_BOTTOM; y += DOT_STEP)
        dot_row(y);
    rect(0, 0, WIDTH, MENU_HEIGHT - 1, C_WHITE, true);
    rect(0, MENU_HEIGHT - 1, WIDTH, 1, C_BLACK, true);
    text(8, 3, C_BLACK, FC_TRANSPARENT, "Fortuna");
    paint_clock();
    paint_panel();
}

// ---- Events ----------------------------------------------------------------------

static void handle(const FcEvent *ev)
{
    if (ev->type != FC_EV_EXPOSE || ev->window != 0)
        return;
    host.exposes++;
    host.last = ev->expose;
    // Exposes for one window come in a row: repaint once, at the last.
    if (ev->expose.count == 0)
        paint_desktop();
}

static void read_events(void)
{
    uint8_t byte;
    FcEvent ev;
    while ((byte = comm_local_event_byte()) != 0xFF)
        if (fc_parser_feed(&host.parser, byte, &ev))
            handle(&ev);
}

static void draw_page(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)fb;
    (void)full;
    if (frame == 0) {
        host = (typeof(host)){};
        fc_parser_init(&host.parser);
        clock_text(host.clock, sizeof host.clock);
        uint8_t b[2];
        run(b, fc_mode_switch(b, sizeof b, FC_MODE_GUI, FC_RESOLUTION_640X480));
    }
    read_events();
    char clock[sizeof host.clock];
    clock_text(clock, sizeof clock);
    if (strcmp(clock, host.clock) != 0) {
        snprintf(host.clock, sizeof host.clock, "%s", clock);
        paint_clock();
    }
}

// The demo sets 640x480 with a single buffer, the WM then switches to GUI
// mode at that resolution.
const DemoPage page_gui = { "GUI", FB_RES_640X480, false, draw_page, nullptr };
