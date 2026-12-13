// GUI: the built-in host. A small window manager running on the card that
// talks to it only through the protocol, as a host on SPI would: it builds
// its commands with the client library, runs them with comm_local_send, and
// reads the events back from the event stream (gui.md § Demo).
//
// The WM asks the card for its info and switches to GUI mode, at 848x480
// when the monitor is 16:9, else 640x480; it paints its desktop on the root whenever the
// root is exposed (the card filled it with black first) and keeps a clock
// in the menu bar (task 17.2). N opens an app window, P a popup, X closes
// the focused one; each window is repainted on its Exposes, and the card clips
// the painting to what shows (task 17.3). App windows have a frame (insets):
// the WM paints the title bar and border into it, the app its client area;
// B takes the focused window's frame off or puts it back with set insets
// (task 17.4). The card places app windows, cascading from the top-left,
// and says where with a "configured" event (task 17.5); the WM places the
// popups itself. The arrow keys move the focused app window (8 px, Shift:
// 1 px; held, they repeat) and M maximizes it below the menu bar or
// restores it, with configure: a move copies its pixels, so it is repainted
// only where it comes out from under something; a resize repaints it whole
// (task 17.6). The card's keyboard and mouse reach the WM as events, tagged
// with their window: a click raises and focuses a window (the card does
// that and says "focus changed"; the WM paints the focused title bar navy,
// the others white), the keys act on the focused window, Alt+Tab or
// Ctrl+Tab focus the next one (set focus), and a click on a popup closes it
// (task 17.7). Title bars have minimize, maximize and close buttons: frame
// zones the WM defines once (zone set 0), which the card turns into
// "frame button" events; the WM draws a button pressed at the press and
// acts on a release inside it. A minimized window is destroyed and waits
// as a button in the menu bar; a click there creates it again (task 17.8).
// The rest of the title bar is a move zone: the card drags the window by
// itself and says where it ended with "configured"; Esc during the drag
// puts it back (the demo's navigation leaves Esc to the card then) (task
// 17.9). The borders and corners are resize zones: the card draws a rubber
// band that follows the pointer and sends "resize requested" at the
// release; the WM answers with configure (task 17.10). The card lets a
// press a few px inside the client area grab the thin border too. The root's
// background is the desktop's dark green (set background), so what a
// window uncovers is filled with it, not black.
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
    CORNER = 10,                              // resize corners: squares on the frame
    MIN_W = 120, MIN_H = 60,                  // the WM's smallest window (resize)
    APP_W = 260, APP_H = 160,
    POPUP_W = 180, POPUP_H = 70,
    STAGGER = 6,                              // popup positions before starting over
    MOVE_STEP = 8,                            // arrow keys; Shift: 1 px
    REPEAT_DELAY = 20,                        // frames before a held arrow repeats
    REPEAT_EVERY = 2,                         // frames between repeats
    KEEP_SHOWING = 16,                        // px of a moved window kept on the desk
    BUTTON_W = 14, BUTTON_H = 12,             // title bar buttons, right to left:
    BUTTON_TOP = 5, BUTTON_STEP = 16,         // close, maximize, minimize
    BUTTON_RIGHT = BORDER + 2,                // from the window's right edge
    BUTTON_CLOSE = 0, BUTTON_MAXIMIZE = 1, BUTTON_MINIMIZE = 2, BUTTONS = 3,
    TASK_X = 72, TASK_W = 50, TASK_GAP = 4,   // minimized windows in the menu bar
    TASK_Y = 2, TASK_H = MENU_HEIGHT - 4,
    KEY_TAB = 0x2B,                           // USB HID
    KEY_RIGHT = 0x4F, KEY_LEFT = 0x50, KEY_DOWN = 0x51, KEY_UP = 0x52,
};

typedef struct {
    uint16_t id;
    bool popup;
    unsigned number;     // "Window 3"
    int16_t x, y;        // apps: where the card placed it ("configured")
    uint16_t w, h;
    uint8_t color;
    bool framed;         // app windows: insets on (B toggles)
    bool minimized;      // destroyed on the card, a button in the menu bar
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
    uint16_t focus;          // as the card last said ("focus changed")
    uint32_t frame;          // the page's frame count
    uint8_t held_key;        // the arrow held (0: none), repeated from held_since
    uint16_t held_window;    // the window it moves
    int held_dx, held_dy;
    uint32_t held_since;
    uint16_t pressed_window;   // a title bar button held down (0: none)
    int pressed_button;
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
        // Static: core 0's stack on the Pico is 4 KB.
        static FcPoint dots[MAX_WIDTH / DOT_STEP];
        uint16_t n = 0;
        for (int x = 4; x < host.width; x += DOT_STEP)
            if (inside(area, x, y) && !inside(panel_and_shadow(), x, y))
                dots[n++] = (FcPoint){ (int16_t)x, (int16_t)y };
        if (n == 0)
            continue;
        static uint8_t b[5 + 4 * (MAX_WIDTH / DOT_STEP)];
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
        "N: new window (the card places it)  P: popup",
        "Click: raise and focus  Alt/Ctrl+Tab: next one",
        "Drag: title bar moves, border resizes (Esc)",
        "Focused one: X close  B frame off/on  M maximize",
        "Arrows (Shift: 1 px) move it. Click a popup: close",
    };
    int x = p.x + 16, y = PANEL_Y + 12;
    text(x, y, C_NAVY, FC_TRANSPARENT, "GUI mode");
    y += 22;
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++, y += 16)
        text(x, y, C_BLACK, FC_TRANSPARENT, lines[i]);
}

// The k-th minimized window's button in the menu bar, and where they all go.
static Box task_box(int k)
{
    return (Box){ TASK_X + k * (TASK_W + TASK_GAP), TASK_Y, TASK_W, TASK_H };
}

static Box taskbar(void)
{
    return (Box){ TASK_X, 0, MAX_OPEN * (TASK_W + TASK_GAP), MENU_HEIGHT - 1 };
}

// The minimized windows' buttons inside area, on the menu bar's white.
static void paint_taskbar(Box area)
{
    int k = 0;
    for (int i = 0; i < host.count; i++) {
        const AppWindow *w = &host.open[i];
        if (!w->minimized)
            continue;
        Box b = task_box(k++);
        if (box_empty(intersect(area, b)))
            continue;
        rect(b.x, b.y, b.w, b.h, C_BLACK, false);
        char label[16];
        snprintf(label, sizeof label, "Win %u", w->number);
        text(b.x + 4, b.y + 1, C_BLACK, FC_TRANSPARENT, label);
    }
}

// The desktop inside area (root coordinates = screen).
static void paint_desktop(Box area)
{
    target(0);
    fill_in(area, (Box){ 0, 0, host.width, MENU_HEIGHT - 1 }, C_WHITE);
    fill_in(area, (Box){ 0, MENU_HEIGHT - 1, host.width, 1 }, C_BLACK);
    if (!box_empty(intersect(area, menu_bar()))) {
        text(8, 3, C_BLACK, FC_TRANSPARENT, "Fortuna");
        paint_taskbar(area);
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

// Title bar button i (BUTTON_CLOSE...) as a frame zone: anchored on the
// right, so it follows the window's width.
static FcZone button_zone(int i)
{
    int x2 = -BUTTON_RIGHT - i * BUTTON_STEP;
    return (FcZone){ (int16_t)(x2 - BUTTON_W), BUTTON_TOP, (int16_t)x2, BUTTON_TOP + BUTTON_H,
                     FC_ZONE_BUTTON(i) };
}

// A title bar button, in frame coordinates: white with a black glyph,
// black with a white one while held down.
static void paint_button(const AppWindow *w, int i)
{
    bool pressed = host.pressed_window == w->id && host.pressed_button == i;
    uint8_t face = pressed ? C_BLACK : C_WHITE, ink = pressed ? C_WHITE : C_BLACK;
    int x = w->w + button_zone(i).x1, y = BUTTON_TOP;
    rect(x, y, BUTTON_W, BUTTON_H, face, true);
    rect(x, y, BUTTON_W, BUTTON_H, C_BLACK, false);
    uint8_t b[16];
    switch (i) {
    case BUTTON_CLOSE:
        run(b, fc_line(b, sizeof b, (int16_t)(x + 4), (int16_t)(y + 3), (int16_t)(x + 9),
                       (int16_t)(y + 8), ink));
        run(b, fc_line(b, sizeof b, (int16_t)(x + 4), (int16_t)(y + 8), (int16_t)(x + 9),
                       (int16_t)(y + 3), ink));
        break;
    case BUTTON_MAXIMIZE:
        rect(x + 3, y + 2, BUTTON_W - 6, BUTTON_H - 4, ink, false);
        hline(x + 3, y + 3, BUTTON_W - 6, ink);
        break;
    default:   // minimize
        rect(x + 3, y + BUTTON_H - 4, BUTTON_W - 6, 2, ink, true);
        break;
    }
}

// The WM's decorations, in frame coordinates (the outer corner): a bevelled
// border and a title bar, navy when the window has the focus, else white,
// with its buttons; each pixel drawn once, but for the buttons.
static void paint_frame(const AppWindow *w)
{
    bool active = w->id == host.focus;
    target_part(w->id, FC_PART_FRAME);
    int ww = w->w, wh = w->h;
    rect(0, 0, ww, wh, C_BLACK, false);
    hline(1, 1, ww - 2, C_WHITE);
    vline(1, 2, wh - 3, C_WHITE);
    hline(2, wh - 2, ww - 3, C_NAVY);
    vline(ww - 2, 2, wh - 4, C_NAVY);
    rect(2, 2, ww - 4, wh - 4, C_BLUE, false);
    hline(BORDER, TITLE_H - 1, ww - 2 * BORDER, C_BLUE);
    rect(BORDER, BORDER, ww - 2 * BORDER, TITLE_H - BORDER - 1, active ? C_NAVY : C_WHITE, true);
    char title[40];
    snprintf(title, sizeof title, "Window %u", w->number);
    text(BORDER + 5, BORDER, active ? C_WHITE : C_BLACK, FC_TRANSPARENT, title);
    for (int i = 0; i < BUTTONS; i++)
        paint_button(w, i);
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

// Creates w on the card at its geometry; app windows get the focus.
static void create_window(const AppWindow *w)
{
    uint8_t b[24];
    run(b, fc_create_window(b, sizeof b, &(FcWindow){
                                .id = w->id, .x = w->x, .y = w->y, .w = w->w, .h = w->h,
                                .background = w->popup ? C_YELLOW : C_WHITE,
                                .flags = w->popup ? FC_WINDOW_POPUP : 0, .insets = insets_of(w) }));
    if (!w->popup)   // creating doesn't move the focus: the WM gives it
        run(b, fc_set_focus(b, sizeof b, w->id));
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
    create_window(&w);
}

// An open window on the card (minimized ones aren't).
static AppWindow *find_window(uint16_t id)
{
    for (int i = 0; i < host.count; i++)
        if (host.open[i].id == id && !host.open[i].minimized)
            return &host.open[i];
    return nullptr;
}

// The app window a key went to (the focused one when it was pressed); null
// for the desktop or a popup (not the WM's to manage).
static AppWindow *app_window(uint16_t id)
{
    AppWindow *w = find_window(id);
    return w != nullptr && !w->popup ? w : nullptr;
}

// B: the window's frame off or back on. The card exposes the whole window
// again, and the Exposes say which parts to repaint.
static void toggle_frame(AppWindow *w)
{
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

// Arrows: the window moves, keeping a corner of it on the desk. A
// maximized one keeps its size but is no longer maximized.
static void move_window(AppWindow *w, int dx, int dy)
{
    w->maximized = false;
    configure(w, clamp(w->x + dx, KEEP_SHOWING - w->w, host.width - KEEP_SHOWING),
              clamp(w->y + dy, MENU_HEIGHT, DESK_BOTTOM - KEEP_SHOWING), w->w, w->h);
}

// M: the window fills the desk (below the menu bar, above the footer), or
// goes back to where it was.
static void toggle_maximize(AppWindow *w)
{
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

// The card's rubber band ended: the WM grants it, but no smaller than
// MIN_W x MIN_H (keeping the edge that wasn't dragged where it is).
static void resize_window(AppWindow *w, const FcResizeRequested *r)
{
    int x = r->x, y = r->y, width = r->w, height = r->h;
    if (width < MIN_W) {
        if (x != w->x)   // the left edge was dragged: the right one stays
            x -= MIN_W - width;
        width = MIN_W;
    }
    if (height < MIN_H) {
        if (y != w->y)
            y -= MIN_H - height;
        height = MIN_H;
    }
    w->maximized = false;
    configure(w, x, y, width, height);
}

// X on an app window, a click on a popup. If it had the focus, the card
// gives it to the topmost window left and says so.
static void close_window(AppWindow *w)
{
    uint8_t b[4];
    run(b, fc_destroy_window(b, sizeof b, w->id));
    for (int i = (int)(w - host.open); i + 1 < host.count; i++)
        host.open[i] = host.open[i + 1];
    host.count--;
}

// The minimize button: the window goes from the card (which gives the
// focus to the topmost one left) to a button in the menu bar.
static void minimize(AppWindow *w)
{
    uint8_t b[4];
    run(b, fc_destroy_window(b, sizeof b, w->id));
    w->minimized = true;
    paint_desktop(taskbar());
}

// A click on its button in the menu bar: the window comes back where it
// was, under a new id (events for the old one may still be on their way),
// raised and focused.
static void restore(AppWindow *w)
{
    w->minimized = false;
    w->id = host.next_id++;
    create_window(w);
    paint_desktop(taskbar());
}

// The minimized window whose menu bar button holds (x, y), or null.
static AppWindow *task_at(int x, int y)
{
    int k = 0;
    for (int i = 0; i < host.count; i++)
        if (host.open[i].minimized && inside(task_box(k++), x, y))
            return &host.open[i];
    return nullptr;
}

// Alt+Tab, Ctrl+Tab: the next app window after the focused one, in the
// order they were opened, raised and focused (set focus).
static void focus_next(void)
{
    int at = -1;
    for (int i = 0; i < host.count; i++)
        if (host.open[i].id == host.focus)
            at = i;
    for (int k = 1; k <= host.count; k++) {
        const AppWindow *w = &host.open[(at + k + host.count) % host.count];
        if (!w->popup && !w->minimized) {
            uint8_t b[4];
            run(b, fc_set_focus(b, sizeof b, w->id));
            return;
        }
    }
}

// The title bars of the windows that gain and lose the focus.
static void focus_changed(uint16_t window, uint16_t previous)
{
    host.focus = window;
    const AppWindow *gained = app_window(window), *lost = app_window(previous);
    if (lost != nullptr && lost->framed)
        paint_frame(lost);
    if (gained != nullptr && gained->framed)
        paint_frame(gained);
}

// A key, as the card sent it: tagged with the window that had the focus
// when it was pressed. The WM keeps every key to itself.
static void key(const FcEvent *ev)
{
    if (!ev->pressed) {
        if (ev->key.hid == host.held_key)
            host.held_key = 0;
        return;
    }
    if (ev->key.hid == KEY_TAB && (ev->modifiers & (INPUT_MOD_ALT | INPUT_MOD_CTRL))) {
        focus_next();
        return;
    }
    switch (ev->key.ch) {
    case 'n': case 'N': open_window(false); return;
    case 'p': case 'P': open_window(true); return;
    default: break;
    }
    AppWindow *w = app_window(ev->window);
    if (w == nullptr)
        return;
    int step = ev->modifiers & INPUT_MOD_SHIFT ? 1 : MOVE_STEP;
    int dx = ev->key.hid == KEY_RIGHT ? step : ev->key.hid == KEY_LEFT ? -step : 0;
    int dy = ev->key.hid == KEY_DOWN ? step : ev->key.hid == KEY_UP ? -step : 0;
    if (dx != 0 || dy != 0) {
        move_window(w, dx, dy);
        host.held_key = ev->key.hid;
        host.held_window = w->id;
        host.held_dx = dx;
        host.held_dy = dy;
        host.held_since = host.frame;
        return;
    }
    switch (ev->key.ch) {
    case 'x': case 'X': close_window(w); break;
    case 'b': case 'B': toggle_frame(w); break;
    case 'm': case 'M': toggle_maximize(w); break;
    default: break;
    }
}

// A press on a popup closes it; the card has raised the window pressed
// (and focused it unless it's a popup) before this comes. A left press on
// the desktop's menu bar restores the minimized window there.
static void button(const FcEvent *ev)
{
    if (!ev->pressed)
        return;
    if (ev->window == 0) {
        AppWindow *w = ev->mouse_button.button == FC_BUTTON_LEFT
                           ? task_at(ev->mouse_button.x, ev->mouse_button.y)
                           : nullptr;
        if (w != nullptr)
            restore(w);
        return;
    }
    AppWindow *w = find_window(ev->window);
    if (w != nullptr && w->popup)
        close_window(w);
}

// A title bar button: drawn pressed at the press; at the release drawn
// as before, and acted on only if the pointer is still inside it.
static void frame_button(const FcEvent *ev)
{
    AppWindow *w = app_window(ev->window);
    int i = ev->frame_button.button;
    if (w == nullptr || i >= BUTTONS)
        return;
    target_part(w->id, FC_PART_FRAME);
    if (ev->pressed) {
        host.pressed_window = w->id;
        host.pressed_button = i;
        paint_button(w, i);
        return;
    }
    host.pressed_window = 0;
    paint_button(w, i);
    if (!ev->frame_button.inside)
        return;
    if (i == BUTTON_CLOSE)
        close_window(w);
    else if (i == BUTTON_MAXIMIZE)
        toggle_maximize(w);
    else
        minimize(w);
}

// ---- Events ----------------------------------------------------------------------

// The info answer (asked for on entering the page): GUI mode at 848x480
// when the monitor is 16:9 (the card offers that resolution then), else
// 640x480. Its root's Expose paints the desktop.
static void start_gui(const FcInfo *info)
{
    bool wide = info->resolutions_single & FC_RES_848X480;
    host.width = wide ? 848 : 640;
    uint8_t b[64];
    run(b, fc_mode_switch(b, sizeof b, FC_MODE_GUI,
                          wide ? FC_RESOLUTION_848X480 : FC_RESOLUTION_640X480));
    // The card fills what windows uncover with the desktop's color, so the
    // moment before the repaint (dots, panel) hardly shows.
    run(b, fc_set_background(b, sizeof b, 0, C_DARK_GREEN));
    // Zone set 0, which new windows use: the title bar buttons, the
    // corners and borders to resize, then the rest of the title bar to
    // drag (the first zone that matches wins; only the frame's pixels of a
    // zone count, so the corners reach into the title bar but not the
    // client area).
    static const FcZone frame_zones[] = {
        { 0, 0, CORNER, CORNER, FC_ZONE_RESIZE_TOP_LEFT },
        { -CORNER, 0, 0, CORNER, FC_ZONE_RESIZE_TOP_RIGHT },
        { 0, -CORNER, CORNER, 0, FC_ZONE_RESIZE_BOTTOM_LEFT },
        { -CORNER, -CORNER, 0, 0, FC_ZONE_RESIZE_BOTTOM_RIGHT },
        { 0, 0, 0, BORDER, FC_ZONE_RESIZE_TOP },
        { 0, -BORDER, 0, 0, FC_ZONE_RESIZE_BOTTOM },
        { 0, 0, BORDER, 0, FC_ZONE_RESIZE_LEFT },
        { -BORDER, 0, 0, 0, FC_ZONE_RESIZE_RIGHT },
        { BORDER, BORDER, -BORDER, TITLE_H - 1, FC_ZONE_MOVE },
    };
    enum { FRAME_ZONES = sizeof frame_zones / sizeof frame_zones[0] };
    FcZone zones[BUTTONS + FRAME_ZONES];
    for (int i = 0; i < BUTTONS; i++)
        zones[i] = button_zone(i);
    memcpy(&zones[BUTTONS], frame_zones, sizeof frame_zones);
    uint8_t z[3 + 9 * (BUTTONS + FRAME_ZONES)];
    run(z, fc_define_zone_set(z, sizeof z, 0, zones, BUTTONS + FRAME_ZONES));
}

static void handle(const FcEvent *ev)
{
    if (ev->type == FC_EV_INFO && host.width == 0) {
        start_gui(&ev->info);
        return;
    }
    if (ev->type == FC_EV_KEYBOARD) {
        key(ev);
        return;
    }
    if (ev->type == FC_EV_MOUSE_BUTTON) {
        button(ev);
        return;
    }
    if (ev->type == FC_EV_FRAME_BUTTON) {
        frame_button(ev);
        return;
    }
    if (ev->type == FC_EV_FOCUS_CHANGED) {
        focus_changed(ev->window, ev->focus_changed.previous);
        return;
    }
    if (ev->type == FC_EV_RESIZE_REQUESTED) {
        AppWindow *w = find_window(ev->window);
        if (w != nullptr)
            resize_window(w, &ev->resize_requested);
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

// 0xFF means "no event" only where an event would start: inside one it is
// an ordinary byte (a negative coordinate, -1 = FF FF), so every byte goes
// to the parser, and reading stops at a 0xFF with no event under way.
static void read_events(void)
{
    for (;;) {
        uint8_t byte = comm_local_event_byte();
        if (byte == 0xFF && host.parser.len == 0)
            return;
        static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
        if (fc_parser_feed(&host.parser, byte, &ev))
            handle(&ev);
    }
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
    AppWindow *moving = app_window(host.held_window);
    if (host.held_key != 0 && moving != nullptr && held >= REPEAT_DELAY
        && held % REPEAT_EVERY == 0)
        move_window(moving, host.held_dx, host.held_dy);
    char clock[sizeof host.clock];
    clock_text(clock, sizeof clock);
    if (strcmp(clock, host.clock) != 0) {
        snprintf(host.clock, sizeof host.clock, "%s", clock);
        paint_clock();
    }
}

// The card's keyboard and mouse go through the card, as a host's would get
// them: they come back as events tagged with their window (handle).
static void input(const InputEvent *ev)
{
    comm_local_input(ev);
}

// The demo sets 640x480 with a single buffer, the WM then switches to GUI
// mode, at 848x480 on a 16:9 monitor (no pillar bars).
const DemoPage page_gui = { "GUI", FB_RES_640X480, false, draw_page, input };
