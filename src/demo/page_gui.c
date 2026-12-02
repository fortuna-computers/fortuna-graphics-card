// GUI: the built-in host. A small window manager running on the card that
// talks to it only through the protocol, as a host on SPI would: it builds
// its commands with the client library, runs them with comm_local_send, and
// reads the events back from the event stream (gui.md § Demo).
//
// The WM switches to GUI mode, paints its desktop on the root whenever the
// root is exposed (the card filled it with black first) and keeps a clock
// in the menu bar (task 17.2). N opens an app window, P a popup, X closes
// the newest; each window is repainted on its Exposes, and the card clips
// the painting to what shows (task 17.3). App windows have a frame (insets):
// the WM paints the title bar and border into it, the app its client area;
// B takes the newest app window's frame off or puts it back with set insets
// (task 17.4). Until the card places windows (17.5) the WM staggers them
// itself.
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
    PANEL_Y = 232,
    PANEL_W = 400,
    PANEL_H = 192,
    MAX_OPEN = 8,                             // windows open at once
    TITLE_H = 20,                             // frame insets: title bar, border
    BORDER = 3,
    APP_W = 260, APP_H = 160,
    POPUP_W = 180, POPUP_H = 70,
    STAGGER = 6,                              // positions before starting over
};

typedef struct {
    uint16_t id;
    bool popup;
    unsigned number;     // "Window 3"
    int16_t x, y;
    uint16_t w, h;
    uint8_t color;
    bool framed;         // app windows: insets on (B toggles)
    unsigned exposes;    // Expose events for it
    uint8_t parts;       // parts exposed in the current batch (1 << FcPart)
} AppWindow;

static struct {
    FcParser parser;
    unsigned exposes;    // Expose events for the root since the page was entered
    FcExpose last;       // the last one
    char clock[16];      // as last painted
    AppWindow open[MAX_OPEN];   // bottom to top, as created
    int count;
    uint16_t next_id;    // ids aren't reused right away (events may be on their way)
    unsigned apps, popups;   // opened so far, for numbering and placing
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

static void target_part(uint16_t window, FcPart part)
{
    uint8_t b[4];
    run(b, fc_set_target(b, sizeof b, window, part));
}

static void target(uint16_t window)
{
    target_part(window, FC_PART_CLIENT);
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
    target(0);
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
        "N: new window  P: popup  X: close the newest",
        "B: newest window's frame off / on",
        "The WM paints frames, apps their client areas.",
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
    target(0);
    rect(0, MENU_HEIGHT, WIDTH, DESK_BOTTOM - MENU_HEIGHT, C_DARK_GREEN, true);
    for (int y = MENU_HEIGHT + 4; y < DESK_BOTTOM; y += DOT_STEP)
        dot_row(y);
    rect(0, 0, WIDTH, MENU_HEIGHT - 1, C_WHITE, true);
    rect(0, MENU_HEIGHT - 1, WIDTH, 1, C_BLACK, true);
    text(8, 3, C_BLACK, FC_TRANSPARENT, "Fortuna");
    paint_clock();
    paint_panel();
}

// ---- Windows -------------------------------------------------------------------

static FcInsets insets_of(const AppWindow *w)
{
    if (!w->framed)
        return (FcInsets){};
    return (FcInsets){ .top = TITLE_H, .left = BORDER, .bottom = BORDER, .right = BORDER };
}

static void hline(int x, int y, int w, uint8_t color) { rect(x, y, w, 1, color, true); }
static void vline(int x, int y, int h, uint8_t color) { rect(x, y, 1, h, color, true); }

// The WM's decorations, in frame coordinates (the outer corner): a bevelled
// border and a navy title bar. Filling the whole window is fine: the card
// keeps frame drawing out of the client area.
static void paint_frame(const AppWindow *w)
{
    target_part(w->id, FC_PART_FRAME);
    rect(0, 0, w->w, w->h, C_BLUE, true);
    rect(0, 0, w->w, w->h, C_BLACK, false);
    hline(1, 1, w->w - 2, C_WHITE);
    vline(1, 1, w->h - 2, C_WHITE);
    hline(1, w->h - 2, w->w - 2, C_NAVY);
    vline(w->w - 2, 1, w->h - 2, C_NAVY);
    rect(BORDER, BORDER, w->w - 2 * BORDER, TITLE_H - BORDER - 1, C_NAVY, true);
    char title[40];
    snprintf(title, sizeof title, "Window %u", w->number);
    text(BORDER + 5, BORDER, C_WHITE, FC_TRANSPARENT, title);
}

// An app's client area: some shapes in its color, which run past its edges
// (the card clips them). Popups: a yellow note.
static void paint_client(const AppWindow *w)
{
    target(w->id);
    FcInsets in = insets_of(w);
    int cw = w->w - in.left - in.right, ch = w->h - in.top - in.bottom;
    char line[40];
    if (w->popup) {
        rect(0, 0, cw, ch, C_BLACK, false);
        snprintf(line, sizeof line, "Popup %u", w->number);
        text(8, 8, C_BLACK, FC_TRANSPARENT, line);
        text(8, 26, C_BLACK, FC_TRANSPARENT, "Stays above windows");
        snprintf(line, sizeof line, "Exposed %u time%s", w->exposes, w->exposes == 1 ? "" : "s");
        text(8, 44, C_NAVY, FC_TRANSPARENT, line);
        return;
    }
    uint8_t b[16];
    run(b, fc_circle(b, sizeof b, (int16_t)(cw - 30), (int16_t)(ch - 20), 70, w->color, true));
    for (int i = 0; i < 6; i++)
        run(b, fc_line(b, sizeof b, (int16_t)(-40 + 24 * i), (int16_t)ch, (int16_t)(60 + 24 * i),
                       0, w->color));
    int y = 8;
    if (!w->framed) {   // no title bar: the app names itself
        snprintf(line, sizeof line, "Window %u, no frame", w->number);
        text(8, y, C_BLACK, FC_TRANSPARENT, line);
        y += 18;
    }
    snprintf(line, sizeof line, "Exposed %u time%s", w->exposes, w->exposes == 1 ? "" : "s");
    text(8, y, C_BLACK, FC_TRANSPARENT, line);
}

static void open_window(bool popup)
{
    if (host.count == MAX_OPEN) {
        printf("demo: GUI host: %d windows open, close one first\n", MAX_OPEN);
        return;
    }
    static const uint8_t colors[] = { C_SKY, C_ORANGE, C_LIME, C_MAGENTA, C_GREEN, C_VIOLET };
    unsigned k = popup ? host.popups++ : host.apps++;
    int step = (int)(k % STAGGER);
    AppWindow w = {
        .id = host.next_id++,
        .popup = popup,
        .number = k + 1,
        .x = (int16_t)(popup ? 400 - 30 * step : 40 + 36 * step),
        .y = (int16_t)(popup ? 60 + 24 * step : 50 + 28 * step),
        .w = popup ? POPUP_W : APP_W,
        .h = popup ? POPUP_H : APP_H,
        .color = colors[k % sizeof colors],
        .framed = !popup,
    };
    host.open[host.count++] = w;
    uint8_t b[24];
    run(b, fc_create_window(b, sizeof b, &(FcWindow){
                                .id = w.id, .x = w.x, .y = w.y, .w = w.w, .h = w.h,
                                .background = popup ? C_YELLOW : C_WHITE,
                                .flags = popup ? FC_WINDOW_POPUP : 0, .insets = insets_of(&w) }));
}

// B: the newest app window's frame off or back on. The card exposes the
// whole window again, and the Exposes say which parts to repaint.
static void toggle_frame(void)
{
    for (int i = host.count - 1; i >= 0; i--) {
        AppWindow *w = &host.open[i];
        if (w->popup)
            continue;
        w->framed = !w->framed;
        uint8_t b[16];
        run(b, fc_set_insets(b, sizeof b, w->id, insets_of(w)));
        return;
    }
}

static void close_newest(void)
{
    if (host.count == 0)
        return;
    uint8_t b[4];
    run(b, fc_destroy_window(b, sizeof b, host.open[--host.count].id));
}

static AppWindow *find_window(uint16_t id)
{
    for (int i = 0; i < host.count; i++)
        if (host.open[i].id == id)
            return &host.open[i];
    return nullptr;
}

// ---- Events ----------------------------------------------------------------------

static void handle(const FcEvent *ev)
{
    if (ev->type != FC_EV_EXPOSE)
        return;
    // Exposes for one window come in a row: repaint the parts they name
    // once, at the last.
    if (ev->window == 0) {
        host.exposes++;
        host.last = ev->expose;
        if (ev->expose.count == 0)
            paint_desktop();
        return;
    }
    AppWindow *w = find_window(ev->window);
    if (w == nullptr)
        return;   // closed meanwhile
    w->exposes++;
    w->parts |= (uint8_t)(1u << ev->part);
    if (ev->expose.count > 0)
        return;
    if (w->parts & (1u << FC_PART_FRAME))
        paint_frame(w);
    if (w->parts & (1u << FC_PART_CLIENT))
        paint_client(w);
    w->parts = 0;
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
        host = (typeof(host)){ .next_id = 1 };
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

// The demo's own keys (input routing to windows comes with task 17.7).
static void input(const InputEvent *ev)
{
    if (ev->type != INPUT_KEY || !ev->pressed)
        return;
    switch (ev->ch) {
    case 'n': case 'N': open_window(false); break;
    case 'p': case 'P': open_window(true); break;
    case 'x': case 'X': close_newest(); break;
    case 'b': case 'B': toggle_frame(); break;
    default: break;
    }
}

// The demo sets 640x480 with a single buffer, the WM then switches to GUI
// mode at that resolution.
const DemoPage page_gui = { "GUI", FB_RES_640X480, false, draw_page, input };
