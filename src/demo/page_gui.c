// GUI: the built-in host. A small window manager running on the card that
// talks to it only through the protocol, as a host on SPI would: it builds
// its commands with the client library, runs them with comm_local_send, and
// reads the events back from the event stream (gui.md § Demo).
//
// The WM asks the card for its info and switches to GUI mode, at 848x480
// when the monitor is 16:9, else 640x480; it paints its desktop on the root whenever the
// root is exposed (the card filled it with black first) and keeps a clock
// in the menu bar (task 17.2). N opens an app window, P a popup, X closes
// the newest; each window is repainted on its Exposes, and the card clips
// the painting to what shows (task 17.3). App windows have a frame (insets):
// the WM paints the title bar and border into it, the app its client area;
// B takes the newest app window's frame off or puts it back with set insets
// (task 17.4). The card places app windows, cascading from the top-left,
// and says where with a "configured" event (task 17.5); the WM places the
// popups itself. The arrow keys move the newest app window (8 px, Shift: 1
// px; held, they repeat) and M maximizes it below the menu bar or restores
// it, with configure: a move copies its pixels, so it is repainted only
// where it comes out from under something; a resize repaints it whole
// (task 17.6).
#include "comm/comm_local.h"
#include "fortuna_client.h"
#include "gfx.h"
#include "output/output.h"
#include "pages.h"

#include <stdio.h>
#include <string.h>

enum {
    MAX_WIDTH = 848,                          // 16:9; 640 on a 4:3 monitor
    MENU_HEIGHT = 20,
    DESK_BOTTOM = 480 - DEMO_FOOTER_HEIGHT,   // the demo's footer is below
    DOT_STEP = 8,
    CLOCK_MARGIN = 10,                        // from the right edge
    PANEL_Y = 232,
    PANEL_W = 400,
    PANEL_H = 208,
    SHADOW = 4,
    MAX_OPEN = 8,                             // windows open at once
    TITLE_H = 20,                             // frame insets: title bar, border
    BORDER = 3,
    APP_W = 260, APP_H = 160,
    POPUP_W = 180, POPUP_H = 70,
    STAGGER = 6,                              // popup positions before starting over
    MOVE_STEP = 8,                            // arrow keys; Shift: 1 px
    REPEAT_DELAY = 20,                        // frames before a held arrow repeats
    REPEAT_EVERY = 2,                         // frames between repeats
    KEEP_SHOWING = 16,                        // px of a moved window kept on the desk
    KEY_RIGHT = 0x4F, KEY_LEFT = 0x50, KEY_DOWN = 0x51, KEY_UP = 0x52, // USB HID
};

typedef struct {
    uint16_t id;
    bool popup;
    unsigned number;     // "Window 3"
    int16_t x, y;        // apps: where the card placed it ("configured")
    uint16_t w, h;
    uint8_t color;
    bool framed;         // app windows: insets on (B toggles)
    bool maximized;      // M; saved: the geometry M restores
    int16_t saved_x, saved_y;
    uint16_t saved_w, saved_h;
    unsigned repaints;   // one per batch of Exposes (they come in a row)
    uint8_t parts;       // parts exposed in the current batch (1 << FcPart)
} AppWindow;

static struct {
    FcParser parser;
    int width;           // the screen's, once in GUI mode (0 before)
    unsigned repaints;   // the root's batches of Exposes since the page was entered
    FcExpose last;       // the last one
    char clock[16];      // as last painted
    AppWindow open[MAX_OPEN];   // bottom to top, as created
    int count;
    uint16_t next_id;    // ids aren't reused right away (events may be on their way)
    unsigned apps, popups;   // opened so far, for numbering and placing
    uint32_t frame;          // the page's frame count
    uint8_t held_key;        // the arrow held (0: none), repeated from held_since
    int held_dx, held_dy;
    uint32_t held_since;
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

// ---- The desktop ---------------------------------------------------------------
//
// The WM repaints only what an Expose names, and draws every pixel once
// (no fill later covered by something else): the screen is shown while it
// is drawn, so overdraw would flicker.

typedef struct {
    int x, y, w, h;
} Box;

// The layout follows the screen's width (640 or 848): the panel is centred.
static Box menu_bar(void) { return (Box){ 0, 0, host.width, MENU_HEIGHT }; }
static Box desk(void) { return (Box){ 0, MENU_HEIGHT, host.width, DESK_BOTTOM - MENU_HEIGHT }; }
static Box panel(void) { return (Box){ (host.width - PANEL_W) / 2, PANEL_Y, PANEL_W, PANEL_H }; }

static Box panel_and_shadow(void)
{
    Box p = panel();
    return (Box){ p.x, p.y, p.w + SHADOW, p.h + SHADOW };
}

static Box intersect(Box a, Box b)
{
    int x1 = a.x > b.x ? a.x : b.x, y1 = a.y > b.y ? a.y : b.y;
    int x2 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
    int y2 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    if (x2 <= x1 || y2 <= y1)
        return (Box){};
    return (Box){ x1, y1, x2 - x1, y2 - y1 };
}

static bool box_empty(Box b) { return b.w <= 0 || b.h <= 0; }

static bool inside(Box b, int x, int y)
{
    return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h;
}

// Fills the part of box inside area.
static void fill_in(Box area, Box box, uint8_t color)
{
    Box b = intersect(area, box);
    if (!box_empty(b))
        rect(b.x, b.y, b.w, b.h, color, true);
}

// Fills area except hole: up to four rectangles around it.
static void fill_around(Box area, Box hole, uint8_t color)
{
    Box h = intersect(area, hole);
    if (box_empty(h)) {
        fill_in(area, area, color);
        return;
    }
    fill_in(area, (Box){ area.x, area.y, area.w, h.y - area.y }, color);
    fill_in(area, (Box){ area.x, h.y + h.h, area.w, area.y + area.h - h.y - h.h }, color);
    fill_in(area, (Box){ area.x, h.y, h.x - area.x, h.h }, color);
    fill_in(area, (Box){ h.x + h.w, h.y, area.x + area.w - h.x - h.w, h.h }, color);
}

// The desktop's dots inside area, outside the panel: one pixel list per row.
static void paint_dots(Box area)
{
    for (int y = MENU_HEIGHT + 4; y < DESK_BOTTOM; y += DOT_STEP) {
        if (y < area.y || y >= area.y + area.h)
            continue;
        FcPoint dots[MAX_WIDTH / DOT_STEP];
        uint16_t n = 0;
        for (int x = 4; x < host.width; x += DOT_STEP)
            if (inside(area, x, y) && !inside(panel_and_shadow(), x, y))
                dots[n++] = (FcPoint){ (int16_t)x, (int16_t)y };
        if (n == 0)
            continue;
        uint8_t b[5 + 4 * (MAX_WIDTH / DOT_STEP)];
        run(b, fc_pixels(b, sizeof b, dots, n, C_GREEN));
    }
}

// "Up 1:02:03", time since the card started (60 VSyncs a second).
static void clock_text(char *out, size_t size)
{
    uint32_t s = output_vsync_count() / 60;
    snprintf(out, size, "Up %u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60),
             (unsigned)(s % 60));
}

// Opaque text: it covers the old one in one pass (the clock only grows).
static void paint_clock(void)
{
    target(0);
    text(host.width - CLOCK_MARGIN - 7 * (int)strlen(host.clock), 3, C_BLACK, C_WHITE,
         host.clock);
}

// The panel's last line, opaque and padded so a shorter one covers a longer.
static void paint_status(void)
{
    target(0);
    char status[64];
    snprintf(status, sizeof status, "Root repainted %u time%s, last %d,%d %ux%u",
             host.repaints, host.repaints == 1 ? "" : "s", host.last.x, host.last.y, host.last.w, host.last.h);
    char padded[64];
    snprintf(padded, sizeof padded, "%-52s", status);
    text(panel().x + 16, PANEL_Y + PANEL_H - 24, C_BLUE, C_WHITE, padded);
}

// The panel inside area: white inside, black border, a shadow down and
// right, desktop in the two notches the shadow leaves. Its fixed text is
// drawn whole: outside area it lands on the same pixels.
static void paint_panel(Box area)
{
    Box p = panel();
    fill_in(area, (Box){ p.x + 1, p.y + 1, p.w - 2, p.h - 2 }, C_WHITE);
    fill_in(area, (Box){ p.x, p.y, p.w, 1 }, C_BLACK);
    fill_in(area, (Box){ p.x, p.y + p.h - 1, p.w, 1 }, C_BLACK);
    fill_in(area, (Box){ p.x, p.y + 1, 1, p.h - 2 }, C_BLACK);
    fill_in(area, (Box){ p.x + p.w - 1, p.y + 1, 1, p.h - 2 }, C_BLACK);
    fill_in(area, (Box){ p.x + p.w, p.y + SHADOW, SHADOW, p.h }, C_BLACK);
    fill_in(area, (Box){ p.x + SHADOW, p.y + p.h, p.w - SHADOW, SHADOW }, C_BLACK);
    fill_in(area, (Box){ p.x + p.w, p.y, SHADOW, SHADOW }, C_DARK_GREEN);
    fill_in(area, (Box){ p.x, p.y + p.h, SHADOW, SHADOW }, C_DARK_GREEN);
    if (box_empty(intersect(area, p)))
        return;
    static const char *const lines[] = {
        "This desktop is drawn by a window manager",
        "running on the card. It talks to the card",
        "only through the protocol, like a host on",
        "SPI: commands in, events out.",
        "",
        "N: new window (the card places it)  P: popup",
        "X: close the newest  B: its frame off / on",
        "Arrows (Shift: 1 px): move it  M: maximize",
        "The WM paints frames, apps their client areas.",
    };
    int x = p.x + 16, y = PANEL_Y + 12;
    text(x, y, C_NAVY, FC_TRANSPARENT, "GUI mode");
    y += 22;
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++, y += 16)
        text(x, y, C_BLACK, FC_TRANSPARENT, lines[i]);
}

// The desktop inside area (root coordinates = screen).
static void paint_desktop(Box area)
{
    target(0);
    fill_in(area, (Box){ 0, 0, host.width, MENU_HEIGHT - 1 }, C_WHITE);
    fill_in(area, (Box){ 0, MENU_HEIGHT - 1, host.width, 1 }, C_BLACK);
    if (!box_empty(intersect(area, menu_bar()))) {
        text(8, 3, C_BLACK, FC_TRANSPARENT, "Fortuna");
        paint_clock();
    }
    Box d = intersect(area, desk());
    if (!box_empty(d)) {
        fill_around(d, panel_and_shadow(), C_DARK_GREEN);
        paint_dots(d);
        paint_panel(d);
    }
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
// border and a navy title bar, each pixel drawn once.
static void paint_frame(const AppWindow *w)
{
    target_part(w->id, FC_PART_FRAME);
    int ww = w->w, wh = w->h;
    rect(0, 0, ww, wh, C_BLACK, false);
    hline(1, 1, ww - 2, C_WHITE);
    vline(1, 2, wh - 3, C_WHITE);
    hline(2, wh - 2, ww - 3, C_NAVY);
    vline(ww - 2, 2, wh - 4, C_NAVY);
    rect(2, 2, ww - 4, wh - 4, C_BLUE, false);
    hline(BORDER, TITLE_H - 1, ww - 2 * BORDER, C_BLUE);
    rect(BORDER, BORDER, ww - 2 * BORDER, TITLE_H - BORDER - 1, C_NAVY, true);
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
        snprintf(line, sizeof line, "Repainted %u time%s", w->repaints, w->repaints == 1 ? "" : "s");
        text(8, 44, C_NAVY, C_YELLOW, line);   // opaque: covers the old count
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
    snprintf(line, sizeof line, "Repainted %u time%s", w->repaints, w->repaints == 1 ? "" : "s");
    text(8, y, C_BLACK, C_WHITE, line);   // opaque: covers the old count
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
        .x = (int16_t)(popup ? 400 - 30 * step : FC_PLACE_AUTO),
        .y = (int16_t)(popup ? 60 + 24 * step : FC_PLACE_AUTO),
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

// The window the keys act on: the newest app window (popups aren't the
// WM's to manage). Null when there is none. Focus comes with task 17.7.
static AppWindow *newest_app(void)
{
    for (int i = host.count - 1; i >= 0; i--)
        if (!host.open[i].popup)
            return &host.open[i];
    return nullptr;
}

// B: the newest app window's frame off or back on. The card exposes the
// whole window again, and the Exposes say which parts to repaint.
static void toggle_frame(void)
{
    AppWindow *w = newest_app();
    if (w == nullptr)
        return;
    w->framed = !w->framed;
    uint8_t b[16];
    run(b, fc_set_insets(b, sizeof b, w->id, insets_of(w)));
}

// Configure: the WM knows the geometry it asks for (no event comes back),
// and paints to it on the Exposes that follow.
static void configure(AppWindow *w, int x, int y, int width, int height)
{
    w->x = (int16_t)x;
    w->y = (int16_t)y;
    w->w = (uint16_t)width;
    w->h = (uint16_t)height;
    uint8_t b[16];
    run(b, fc_configure_window(b, sizeof b, w->id, w->x, w->y, w->w, w->h));
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// Arrows: the newest app window moves, keeping a corner of it on the desk.
// A maximized one keeps its size but is no longer maximized.
static void move_newest(int dx, int dy)
{
    AppWindow *w = newest_app();
    if (w == nullptr)
        return;
    w->maximized = false;
    configure(w, clamp(w->x + dx, KEEP_SHOWING - w->w, host.width - KEEP_SHOWING),
              clamp(w->y + dy, MENU_HEIGHT, DESK_BOTTOM - KEEP_SHOWING), w->w, w->h);
}

// M: the newest app window fills the desk (below the menu bar, above the
// footer), or goes back to where it was.
static void toggle_maximize(void)
{
    AppWindow *w = newest_app();
    if (w == nullptr)
        return;
    if (w->maximized) {
        w->maximized = false;
        configure(w, w->saved_x, w->saved_y, w->saved_w, w->saved_h);
        return;
    }
    w->maximized = true;
    w->saved_x = w->x;
    w->saved_y = w->y;
    w->saved_w = w->w;
    w->saved_h = w->h;
    Box d = desk();
    configure(w, d.x, d.y, d.w, d.h);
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

// The info answer (asked for on entering the page): GUI mode at 848x480
// when the monitor is 16:9 (the card offers that resolution then), else
// 640x480. Its root's Expose paints the desktop.
static void start_gui(const FcInfo *info)
{
    bool wide = info->resolutions_single & FC_RES_848X480;
    host.width = wide ? 848 : 640;
    uint8_t b[2];
    run(b, fc_mode_switch(b, sizeof b, FC_MODE_GUI,
                          wide ? FC_RESOLUTION_848X480 : FC_RESOLUTION_640X480));
}

static void handle(const FcEvent *ev)
{
    if (ev->type == FC_EV_INFO && host.width == 0) {
        start_gui(&ev->info);
        return;
    }
    if (ev->type == FC_EV_CONFIGURED) {
        AppWindow *w = find_window(ev->window);
        if (w != nullptr) {
            w->x = ev->configured.x;
            w->y = ev->configured.y;
        }
        return;
    }
    if (ev->type != FC_EV_EXPOSE)
        return;
    // The desktop is repainted rectangle by rectangle. An app window's
    // Exposes come in a row: its parts named are repainted once, at the last.
    if (ev->window == 0) {
        host.last = ev->expose;
        paint_desktop((Box){ ev->expose.x, ev->expose.y, ev->expose.w, ev->expose.h });
        if (ev->expose.count == 0) {
            host.repaints++;
            paint_status();
        }
        return;
    }
    AppWindow *w = find_window(ev->window);
    if (w == nullptr)
        return;   // closed meanwhile
    w->parts |= (uint8_t)(1u << ev->part);
    if (ev->expose.count > 0)
        return;
    w->repaints++;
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
        uint8_t b[1];
        run(b, fc_info(b, sizeof b));
    }
    host.frame = frame;
    read_events();
    if (host.width == 0)
        return;   // not in GUI mode yet
    // A held arrow repeats (the card's input has no key repeat).
    uint32_t held = frame - host.held_since;
    if (host.held_key != 0 && held >= REPEAT_DELAY && held % REPEAT_EVERY == 0)
        move_newest(host.held_dx, host.held_dy);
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
    if (ev->type != INPUT_KEY)
        return;
    if (!ev->pressed) {
        if (ev->hid == host.held_key)
            host.held_key = 0;
        return;
    }
    int step = ev->modifiers & INPUT_MOD_SHIFT ? 1 : MOVE_STEP;
    int dx = ev->hid == KEY_RIGHT ? step : ev->hid == KEY_LEFT ? -step : 0;
    int dy = ev->hid == KEY_DOWN ? step : ev->hid == KEY_UP ? -step : 0;
    if (dx != 0 || dy != 0) {
        move_newest(dx, dy);
        host.held_key = ev->hid;
        host.held_dx = dx;
        host.held_dy = dy;
        host.held_since = host.frame;
        return;
    }
    switch (ev->ch) {
    case 'n': case 'N': open_window(false); break;
    case 'p': case 'P': open_window(true); break;
    case 'x': case 'X': close_newest(); break;
    case 'b': case 'B': toggle_frame(); break;
    case 'm': case 'M': toggle_maximize(); break;
    default: break;
    }
}

// The demo sets 640x480 with a single buffer, the WM then switches to GUI
// mode, at 848x480 on a 16:9 monitor (no pillar bars).
const DemoPage page_gui = { "GUI", FB_RES_640X480, false, draw_page, input };
