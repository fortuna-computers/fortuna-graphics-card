// GUI: a small desktop the card draws itself. A menu bar with one menu and
// a clock, two desktop icons, and two windows (About, Widgets) to drag by the
// title bar, raise with a click, close, and open again (double click an icon
// or use the menu). The two pages show the same desktop in two looks
// (gui.h). 640x480, double buffer: the whole screen is painted, back to
// front, in the two frames after anything changes (one per buffer), and left
// alone otherwise; the pointer is the card's own, drawn by the output.
#include "fonts/builtin.h"
#include "gfx.h"
#include "gui.h"
#include "output/output.h"
#include "pages.h"

#include <stdio.h>
#include <string.h>

enum {
    MENU_HEIGHT = 20,
    DESK_BOTTOM = 480 - DEMO_FOOTER_HEIGHT,
    ICON_SIZE = 32,
    DOUBLE_CLICK = 30,   // VSyncs
    MENU_ITEM_HEIGHT = 18,
    KEY_DOWN = 0x51,
    KEY_UP = 0x52,
};

// ---- State -------------------------------------------------------------------

typedef enum { WIN_ABOUT, WIN_WIDGETS, WIN_COUNT } WindowId;

static const struct {
    const char *title;
    GuiRect home;   // where it opens first, and after "Arrange windows"
} window_defs[WIN_COUNT] = {
    [WIN_ABOUT] = { "About Fortuna", { 334, 250, 290, 194 } },
    [WIN_WIDGETS] = { "Widgets", { 104, 40, 340, 292 } },
};

static const struct {
    const char *name;
    uint8_t color;
} accents[] = { { "Navy", C_NAVY }, { "Green", C_GREEN }, { "Magenta", C_MAGENTA } };

static const char *const font_names[] = { "Fortuna 7x14", "Toshiba 8x15", "VGA 8x16",
                                          "IBM 8x16" };
static const Font *const fonts[] = { &font_fortuna, &font_toshiba, &font_vga, &font_ibm };

static struct {
    bool ready;
    GuiRect win[WIN_COUNT];
    bool open[WIN_COUNT];
    WindowId order[WIN_COUNT];   // back to front
    int dirty;                   // frames still to paint

    // Mouse
    int dragging;                // a window being moved, or -1
    int drag_dx, drag_dy;        // pointer minus window corner
    int pressed;                 // the control held down (Control index), or -1
    bool pressed_inside;         // pointer still over it
    bool menu_open;
    int menu_hover;              // dropdown item under the pointer, or -1
    int icon_selected;           // or -1
    uint32_t last_icon_click;    // VSync of the last click on an icon

    // The Widgets window's values
    int seconds, dots, accent, speed, font;
    int progress_milli;          // 0..100000
    bool running;

    char clock[16];              // as last painted
} gui;

static uint8_t accent(void)
{
    return accents[gui.accent].color;
}

static void changed(void)
{
    gui.dirty = 2;
}

static void raise(WindowId id)
{
    int j = 0;
    for (int i = 0; i < WIN_COUNT; i++)
        if (gui.order[i] != id)
            gui.order[j++] = gui.order[i];
    gui.order[WIN_COUNT - 1] = id;
    gui.open[id] = true;
    changed();
}

static void arrange(void)
{
    for (int i = 0; i < WIN_COUNT; i++) {
        gui.win[i] = window_defs[i].home;
        gui.order[i] = (WindowId)(WIN_COUNT - 1 - i);
        gui.open[i] = true;
    }
    changed();
}

static void setup(void)
{
    if (gui.ready)
        return;
    gui.ready = true;
    arrange();
    gui.dragging = gui.pressed = gui.menu_hover = gui.icon_selected = -1;
    gui.seconds = gui.dots = 1;
    gui.speed = 50;
    gui.progress_milli = 35000;
}

// The front window, or -1 when all are closed.
static int front(void)
{
    for (int i = WIN_COUNT - 1; i >= 0; i--)
        if (gui.open[gui.order[i]])
            return gui.order[i];
    return -1;
}

// ---- Controls ----------------------------------------------------------------

typedef enum { K_HEADING, K_HINT, K_CHECK, K_RADIO, K_SLIDER, K_BUTTON, K_PROGRESS, K_LIST,
               K_PREVIEW, K_PERCENT, K_LOGO } Kind;

typedef struct {
    WindowId window;
    Kind kind;
    GuiRect r;             // relative to the window's top-left corner
    const char *label;
    int *value;            // check: 0/1; radio: the group's choice; slider, list: the value
    int choice;            // radio: the value it stands for
    void (*action)(void);  // button: on release over it
} Control;

static void close_about(void)
{
    gui.open[WIN_ABOUT] = false;
    changed();
}

static void run_progress(void)
{
    gui.progress_milli = 0;
    gui.running = true;
}

static const Control controls[] = {
    { WIN_ABOUT, K_LOGO, { 16, 30, 258, 36 }, nullptr, nullptr, 0, nullptr },
    { WIN_ABOUT, K_HINT, { 16, 76, 0, 0 }, "A desktop the card draws itself,", nullptr, 0,
      nullptr },
    { WIN_ABOUT, K_HINT, { 16, 92, 0, 0 }, "out of rectangles, lines, circles", nullptr, 0,
      nullptr },
    { WIN_ABOUT, K_HINT, { 16, 108, 0, 0 }, "and text: not one image.", nullptr, 0, nullptr },
    { WIN_ABOUT, K_HEADING, { 16, 130, 0, 0 }, "Drag a title, double click an icon.", nullptr, 0,
      nullptr },
    { WIN_ABOUT, K_BUTTON, { 111, 158, 68, 24 }, "OK", nullptr, 0, close_about },

    { WIN_WIDGETS, K_HEADING, { 16, 30, 0, 0 }, "Options", nullptr, 0, nullptr },
    { WIN_WIDGETS, K_CHECK, { 16, 52, 150, 14 }, "Clock seconds", &gui.seconds, 0, nullptr },
    { WIN_WIDGETS, K_CHECK, { 16, 74, 150, 14 }, "Dotted desktop", &gui.dots, 0, nullptr },
    { WIN_WIDGETS, K_HEADING, { 190, 30, 0, 0 }, "Accent", nullptr, 0, nullptr },
    { WIN_WIDGETS, K_RADIO, { 190, 52, 120, 14 }, "Navy", &gui.accent, 0, nullptr },
    { WIN_WIDGETS, K_RADIO, { 190, 74, 120, 14 }, "Green", &gui.accent, 1, nullptr },
    { WIN_WIDGETS, K_RADIO, { 190, 96, 120, 14 }, "Magenta", &gui.accent, 2, nullptr },
    { WIN_WIDGETS, K_HEADING, { 16, 122, 0, 0 }, "Speed", nullptr, 0, nullptr },
    { WIN_WIDGETS, K_SLIDER, { 70, 120, 200, GUI_SLIDER_HEIGHT }, nullptr, &gui.speed, 0,
      nullptr },
    { WIN_WIDGETS, K_PERCENT, { 282, 122, 0, 0 }, nullptr, &gui.speed, 0, nullptr },
    { WIN_WIDGETS, K_PROGRESS, { 16, 154, 230, 18 }, nullptr, nullptr, 0, nullptr },
    { WIN_WIDGETS, K_BUTTON, { 256, 151, 68, 24 }, "Run", nullptr, 0, run_progress },
    { WIN_WIDGETS, K_HEADING, { 16, 186, 0, 0 }, "Font", nullptr, 0, nullptr },
    { WIN_WIDGETS, K_LIST, { 16, 206, 150, 4 * GUI_LIST_ROW + 4 }, nullptr, &gui.font, 0,
      nullptr },
    { WIN_WIDGETS, K_PREVIEW, { 176, 206, 148, 4 * GUI_LIST_ROW + 4 }, nullptr, &gui.font, 0,
      nullptr },
};

enum { CONTROL_COUNT = (int)(sizeof controls / sizeof controls[0]) };

static GuiRect on_screen(const Control *c)
{
    GuiRect w = gui.win[c->window];
    return (GuiRect){ (int16_t)(w.x + c->r.x), (int16_t)(w.y + c->r.y), c->r.w, c->r.h };
}

// The About window's logo: the icon, then FORTUNA in big letters.
static void about_icon(Framebuffer *fb, int x, int y);

static void draw_logo(Framebuffer *fb, const GuiTheme *t, GuiRect r)
{
    about_icon(fb, r.x, r.y + 2);
    gfx_big_text(fb, r.x + 48 + 1, r.y + 3, gfx_vga(), "FORTUNA", 2, 2, t->light);
    gfx_big_text(fb, r.x + 48, r.y + 2, gfx_vga(), "FORTUNA", 2, 2, accent());
}

static void draw_preview(Framebuffer *fb, const GuiTheme *t, GuiRect r, const Font *f)
{
    gui_panel(fb, t, r, true);
    static const char *const lines[] = { "Hello, world!", "AaBbCcDdEe", "0123456789" };
    for (int i = 0; i < 3; i++)
        gfx_text(fb, r.x + 6, r.y + 6 + i * (f->height + 4), f, t->text, lines[i]);
}

static void draw_control(Framebuffer *fb, const GuiTheme *t, int index)
{
    const Control *c = &controls[index];
    GuiRect r = on_screen(c);
    const Font *font = gui_font();
    char text[8];
    switch (c->kind) {
    case K_HEADING: gfx_text(fb, r.x, r.y, font, t->heading, c->label); break;
    case K_HINT: gfx_text(fb, r.x, r.y, font, t->dim_text, c->label); break;
    case K_CHECK: gui_checkbox(fb, t, r.x, r.y, c->label, *c->value != 0); break;
    case K_RADIO: gui_radio(fb, t, r.x, r.y, c->label, *c->value == c->choice); break;
    case K_SLIDER: gui_slider(fb, t, r, *c->value); break;
    case K_PERCENT:
        snprintf(text, sizeof text, "%d%%", *c->value);
        gfx_text(fb, r.x, r.y, font, t->text, text);
        break;
    case K_BUTTON:
        gui_button(fb, t, r, c->label, gui.pressed == index && gui.pressed_inside, accent());
        break;
    case K_PROGRESS: gui_progress(fb, t, r, gui.progress_milli / 1000, accent()); break;
    case K_LIST:
        gui_list(fb, t, r, font_names, (int)(sizeof font_names / sizeof font_names[0]),
                 *c->value, accent());
        break;
    case K_PREVIEW: draw_preview(fb, t, r, fonts[*c->value]); break;
    case K_LOGO: draw_logo(fb, t, r); break;
    }
}

// Pointer pressed on a control; true when it took the click.
static bool press_control(int index, int x, int y)
{
    const Control *c = &controls[index];
    GuiRect r = on_screen(c);
    if (!gui_inside(r, x, y))
        return false;
    switch (c->kind) {
    case K_CHECK: *c->value = !*c->value; break;
    case K_RADIO: *c->value = c->choice; break;
    case K_SLIDER: *c->value = gui_slider_value(r, x); break;
    case K_LIST: {
        int row = (y - r.y - 2) / GUI_LIST_ROW;
        if (row >= 0 && row < (int)(sizeof font_names / sizeof font_names[0]))
            *c->value = row;
        break;
    }
    case K_BUTTON: gui.pressed_inside = true; break;
    default: return false;
    }
    gui.pressed = index;
    changed();
    return true;
}

// Pointer moved with the button held.
static void hold_control(int x, int y)
{
    const Control *c = &controls[gui.pressed];
    GuiRect r = on_screen(c);
    if (c->kind == K_SLIDER) {
        int v = gui_slider_value(r, x);
        if (v != *c->value) {
            *c->value = v;
            changed();
        }
    } else if (c->kind == K_BUTTON && gui_inside(r, x, y) != gui.pressed_inside) {
        gui.pressed_inside = !gui.pressed_inside;
        changed();
    }
}

static void release_control(void)
{
    const Control *c = &controls[gui.pressed];
    if (c->kind == K_BUTTON) {
        if (gui.pressed_inside)
            c->action();
        changed();
    }
    gui.pressed = -1;
    gui.pressed_inside = false;
}

// ---- Desktop icons -----------------------------------------------------------

static void about_icon(Framebuffer *fb, int x, int y)
{
    fb_fill_circle(fb, (int16_t)(x + 16), (int16_t)(y + 16), 15, accent());
    fb_circle(fb, (int16_t)(x + 16), (int16_t)(y + 16), 15, C_WHITE);
    fb_fill_rect(fb, (int16_t)(x + 14), (int16_t)(y + 7), 4, 4, C_WHITE);
    fb_fill_rect(fb, (int16_t)(x + 14), (int16_t)(y + 13), 4, 12, C_WHITE);
}

// A tiny window with a check box and a slider.
static void widgets_icon(Framebuffer *fb, int x, int y)
{
    fb_fill_rect(fb, (int16_t)(x + 1), (int16_t)(y + 3), 30, 26, C_WHITE);
    fb_rect(fb, (int16_t)(x + 1), (int16_t)(y + 3), 30, 26, C_BLACK);
    fb_fill_rect(fb, (int16_t)(x + 2), (int16_t)(y + 4), 28, 5, accent());
    fb_rect(fb, (int16_t)(x + 5), (int16_t)(y + 12), 6, 6, C_BLACK);
    fb_line(fb, (int16_t)(x + 6), (int16_t)(y + 14), (int16_t)(x + 8), (int16_t)(y + 16), C_BLACK);
    fb_line(fb, (int16_t)(x + 8), (int16_t)(y + 16), (int16_t)(x + 12), (int16_t)(y + 11),
            C_BLACK);
    fb_fill_rect(fb, (int16_t)(x + 5), (int16_t)(y + 23), 22, 2, C_BLACK);
    fb_fill_rect(fb, (int16_t)(x + 17), (int16_t)(y + 20), 4, 8, C_BLACK);
}

static const struct {
    WindowId window;
    const char *label;
    void (*draw)(Framebuffer *fb, int x, int y);
    int16_t x, y;
} icons[] = {
    { WIN_ABOUT, "About", about_icon, 28, 44 },
    { WIN_WIDGETS, "Widgets", widgets_icon, 28, 116 },
};

enum { ICON_COUNT = (int)(sizeof icons / sizeof icons[0]) };

static GuiRect icon_area(int i)
{
    return (GuiRect){ (int16_t)(icons[i].x - 16), icons[i].y, ICON_SIZE + 32, ICON_SIZE + 22 };
}

static void draw_icons(Framebuffer *fb, const GuiTheme *t)
{
    const Font *f = gui_font();
    for (int i = 0; i < ICON_COUNT; i++) {
        icons[i].draw(fb, icons[i].x, icons[i].y);
        int w = gfx_text_width(f, icons[i].label);
        int x = icons[i].x + ICON_SIZE / 2 - w / 2;
        int y = icons[i].y + ICON_SIZE + 4;
        bool on = i == gui.icon_selected;
        fb_fill_rect(fb, (int16_t)(x - 3), (int16_t)y, (uint16_t)(w + 6), (uint16_t)f->height,
                     on ? accent() : t->desktop);
        gfx_text(fb, x, y, f, C_WHITE, icons[i].label);
    }
}

static void click_icon(int i)
{
    uint32_t now = output_vsync_count();
    if (gui.icon_selected == i && now - gui.last_icon_click <= DOUBLE_CLICK)
        raise(icons[i].window);
    gui.icon_selected = i;
    gui.last_icon_click = now;
    changed();
}

// ---- Menu bar ----------------------------------------------------------------

static const GuiRect menu_title = { 6, 0, 72, MENU_HEIGHT };

static void open_about(void)
{
    raise(WIN_ABOUT);
}

static void open_widgets(void)
{
    raise(WIN_WIDGETS);
}

// Dropdown items; a null label is a separator.
static const struct {
    const char *label;
    void (*action)(void);
} menu_items[] = {
    { "About Fortuna", open_about },
    { "Widgets", open_widgets },
    { nullptr, nullptr },
    { "Arrange windows", arrange },
};

enum { MENU_ITEM_COUNT = (int)(sizeof menu_items / sizeof menu_items[0]) };

static GuiRect dropdown(void)
{
    return (GuiRect){ menu_title.x, MENU_HEIGHT, 170, MENU_ITEM_COUNT * MENU_ITEM_HEIGHT + 6 };
}

static int dropdown_item_at(int x, int y)
{
    GuiRect d = dropdown();
    if (!gui_inside(d, x, y))
        return -1;
    int i = (y - d.y - 3) / MENU_ITEM_HEIGHT;
    return i >= 0 && i < MENU_ITEM_COUNT && menu_items[i].label != nullptr ? i : -1;
}

// "Up 1:02:03", time since the card started (60 VSyncs a second).
static void clock_text(char *out, size_t size)
{
    uint32_t s = output_vsync_count() / 60;
    if (gui.seconds)
        snprintf(out, size, "Up %u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60),
                 (unsigned)(s % 60));
    else
        snprintf(out, size, "Up %u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60));
}

static void draw_menu_bar(Framebuffer *fb, const GuiTheme *t)
{
    const Font *f = gui_font();
    fb_fill_rect(fb, 0, 0, 640, MENU_HEIGHT - 1, t->menubar);
    fb_fill_rect(fb, 0, MENU_HEIGHT - 1, 640, 1, t->frame);
    uint8_t ink = t->menubar_text;
    if (gui.menu_open) {
        fb_fill_rect(fb, menu_title.x, 0, menu_title.w, MENU_HEIGHT - 1, accent());
        ink = C_WHITE;
    }
    gfx_text(fb, menu_title.x + 8, 3, f, ink, "Fortuna");
    gfx_text(fb, 640 - 10 - gfx_text_width(f, gui.clock), 3, f, t->menubar_text, gui.clock);
    gfx_text(fb, 270, 3, f, t->menubar_text, t->name);
}

static void draw_dropdown(Framebuffer *fb, const GuiTheme *t)
{
    GuiRect d = dropdown();
    gui_panel(fb, t, d, false);
    for (int i = 0; i < MENU_ITEM_COUNT; i++) {
        int y = d.y + 3 + i * MENU_ITEM_HEIGHT;
        if (menu_items[i].label == nullptr) {
            fb_fill_rect(fb, (int16_t)(d.x + 4), (int16_t)(y + MENU_ITEM_HEIGHT / 2),
                         (uint16_t)(d.w - 8), 1, t->bevels ? t->shadow : t->frame);
            continue;
        }
        bool on = i == gui.menu_hover;
        if (on)
            fb_fill_rect(fb, (int16_t)(d.x + 3), (int16_t)y, (uint16_t)(d.w - 6),
                         MENU_ITEM_HEIGHT, accent());
        gfx_text(fb, d.x + 12, y + 2, gui_font(), on ? C_WHITE : t->text, menu_items[i].label);
    }
}

// ---- Painting ----------------------------------------------------------------

static void draw_desktop(Framebuffer *fb, const GuiTheme *t)
{
    fb_fill_rect(fb, 0, MENU_HEIGHT, 640, DESK_BOTTOM - MENU_HEIGHT, t->desktop);
    if (gui.dots)
        for (int y = MENU_HEIGHT + 4; y < DESK_BOTTOM; y += 8)
            for (int x = 4; x < 640; x += 8)
                fb_set_pixel(fb, (int16_t)x, (int16_t)y, t->desktop_dots);
    draw_icons(fb, t);
}

static void draw_windows(Framebuffer *fb, const GuiTheme *t)
{
    int top = front();
    for (int i = 0; i < WIN_COUNT; i++) {
        WindowId id = gui.order[i];
        if (!gui.open[id])
            continue;
        gui_window(fb, t, gui.win[id], window_defs[id].title, (int)id == top, accent());
        for (int c = 0; c < CONTROL_COUNT; c++)
            if (controls[c].window == id)
                draw_control(fb, t, c);
    }
}

// Moves the progress bar while it runs; true when it moved.
static bool advance(void)
{
    if (!gui.running)
        return false;
    gui.progress_milli += 100 + gui.speed * 8;
    if (gui.progress_milli >= 100000) {
        gui.progress_milli = 100000;
        gui.running = false;
    }
    return true;
}

static void draw(Framebuffer *fb, const GuiTheme *t, bool full)
{
    setup();
    if (advance())
        changed();
    char clock[sizeof gui.clock];
    clock_text(clock, sizeof clock);
    if (strcmp(clock, gui.clock) != 0) {
        snprintf(gui.clock, sizeof gui.clock, "%s", clock);
        changed();
    }
    if (!full && gui.dirty == 0)
        return;
    if (gui.dirty > 0)
        gui.dirty--;
    draw_desktop(fb, t);
    draw_windows(fb, t);
    draw_menu_bar(fb, t);
    if (gui.menu_open)
        draw_dropdown(fb, t);
}

static void draw_classic(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    draw(fb, &gui_classic, full);
}

static void draw_flat(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    draw(fb, &gui_flat, full);
}

// ---- Input -------------------------------------------------------------------

static void press_menu(int x, int y)
{
    int item = dropdown_item_at(x, y);
    gui.menu_open = false;
    gui.menu_hover = -1;
    if (item >= 0)
        menu_items[item].action();
    changed();
}

// The front-most open window at (x, y), or -1.
static int window_at(int x, int y)
{
    for (int i = WIN_COUNT - 1; i >= 0; i--) {
        WindowId id = gui.order[i];
        if (gui.open[id] && gui_inside(gui.win[id], x, y))
            return id;
    }
    return -1;
}

static void press_window(WindowId id, int x, int y)
{
    raise(id);
    GuiRect w = gui.win[id];
    if (gui_inside(gui_close_box(w), x, y)) {
        gui.open[id] = false;
        return;
    }
    if (y < w.y + GUI_TITLE_HEIGHT) {
        gui.dragging = id;
        gui.drag_dx = x - w.x;
        gui.drag_dy = y - w.y;
        return;
    }
    for (int c = 0; c < CONTROL_COUNT; c++)
        if (controls[c].window == id && press_control(c, x, y))
            return;
}

static void press(int x, int y)
{
    if (gui.menu_open) {   // a click anywhere closes the menu, or picks an item
        press_menu(x, y);
        return;
    }
    if (gui_inside(menu_title, x, y)) {
        gui.menu_open = true;
        changed();
        return;
    }
    int id = window_at(x, y);
    if (id >= 0) {
        press_window((WindowId)id, x, y);
        return;
    }
    for (int i = 0; i < ICON_COUNT; i++)
        if (gui_inside(icon_area(i), x, y)) {
            click_icon(i);
            return;
        }
    if (gui.icon_selected >= 0) {
        gui.icon_selected = -1;
        changed();
    }
}

// The title bar stays on the desktop, and some of the window on screen.
static void drag_to(int x, int y)
{
    GuiRect *w = &gui.win[gui.dragging];
    int nx = x - gui.drag_dx, ny = y - gui.drag_dy;
    int min_x = 60 - w->w, max_x = 640 - 60;
    int max_y = DESK_BOTTOM - GUI_TITLE_HEIGHT;
    nx = nx < min_x ? min_x : nx > max_x ? max_x : nx;
    ny = ny < MENU_HEIGHT ? MENU_HEIGHT : ny > max_y ? max_y : ny;
    if (nx != w->x || ny != w->y) {
        w->x = (int16_t)nx;
        w->y = (int16_t)ny;
        changed();
    }
}

static void move(int x, int y)
{
    if (gui.dragging >= 0) {
        drag_to(x, y);
    } else if (gui.pressed >= 0) {
        hold_control(x, y);
    } else if (gui.menu_open) {
        int item = dropdown_item_at(x, y);
        if (item != gui.menu_hover) {
            gui.menu_hover = item;
            changed();
        }
    }
}

static void release(void)
{
    gui.dragging = -1;
    if (gui.pressed >= 0)
        release_control();
}

// Up and Down move through the font list while Widgets is in front.
static void key(uint8_t hid)
{
    if (front() != WIN_WIDGETS)
        return;
    int n = (int)(sizeof font_names / sizeof font_names[0]);
    if (hid == KEY_DOWN && gui.font < n - 1)
        gui.font++;
    else if (hid == KEY_UP && gui.font > 0)
        gui.font--;
    else
        return;
    changed();
}

static void input(const InputEvent *ev)
{
    setup();
    switch (ev->type) {
    case INPUT_KEY:
        if (ev->pressed)
            key(ev->hid);
        break;
    case INPUT_MOUSE_MOTION: move(ev->x, ev->y); break;
    case INPUT_MOUSE_BUTTON:
        if (ev->button != INPUT_BUTTON_LEFT)
            break;
        if (ev->pressed)
            press(ev->x, ev->y);
        else
            release();
        break;
    }
}

const DemoPage page_gui_classic = { "GUI, classic", FB_RES_640X480, true, draw_classic, input };
const DemoPage page_gui_flat = { "GUI, flat", FB_RES_640X480, true, draw_flat, input };
