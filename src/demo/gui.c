#include "gui.h"

#include "gfx.h"

// Bevels need a gray the palette doesn't have: the classic look is built on
// cyan, lit with white and shaded with sky and black.
const GuiTheme gui_classic = {
    .name = "Classic",
    .bevels = true,
    .desktop = C_SKY, .desktop_dots = C_CYAN,
    .menubar = C_WHITE, .menubar_text = C_BLACK,
    .face = C_CYAN, .text = C_BLACK, .heading = C_NAVY, .dim_text = C_BLUE,
    .light = C_WHITE, .shadow = C_SKY, .dark = C_BLACK, .frame = C_BLACK,
    .field = C_WHITE, .mark = C_BLACK,
    .title_inactive = C_SKY, .title_inactive_text = C_WHITE,
};

// The rest of the demo's look: black, one-pixel sky lines, navy grid dots.
const GuiTheme gui_flat = {
    .name = "Flat",
    .bevels = false,
    .desktop = C_BLACK, .desktop_dots = C_NAVY,
    .menubar = C_NAVY, .menubar_text = C_WHITE,
    .face = C_BLACK, .text = C_WHITE, .heading = C_YELLOW, .dim_text = C_SKY,
    .light = C_SKY, .shadow = C_SKY, .dark = C_SKY, .frame = C_SKY,
    .field = C_BLACK, .mark = C_YELLOW,
    .title_inactive = C_BLACK, .title_inactive_text = C_SKY,
};

const Font *gui_font(void)
{
    return gfx_fortuna();
}

static void fill(Framebuffer *fb, GuiRect r, uint8_t c)
{
    fb_fill_rect(fb, r.x, r.y, r.w, r.h, c);
}

static GuiRect inset(GuiRect r, int n)
{
    return (GuiRect){ (int16_t)(r.x + n), (int16_t)(r.y + n), (uint16_t)(r.w - 2 * n),
                      (uint16_t)(r.h - 2 * n) };
}

// Top and left edges in tl, bottom and right in br.
static void bevel(Framebuffer *fb, GuiRect r, uint8_t tl, uint8_t br)
{
    fb_fill_rect(fb, r.x, r.y, r.w, 1, tl);
    fb_fill_rect(fb, r.x, r.y, 1, r.h, tl);
    fb_fill_rect(fb, r.x, (int16_t)(r.y + r.h - 1), r.w, 1, br);
    fb_fill_rect(fb, (int16_t)(r.x + r.w - 1), r.y, 1, r.h, br);
}

static void text(Framebuffer *fb, int x, int y, uint8_t c, const char *s)
{
    gfx_text(fb, x, y, gui_font(), c, s);
}

void gui_panel(Framebuffer *fb, const GuiTheme *t, GuiRect r, bool sunken)
{
    fill(fb, r, sunken ? t->field : t->face);
    if (!t->bevels) {
        fb_rect(fb, r.x, r.y, r.w, r.h, t->frame);
    } else if (sunken) {
        bevel(fb, r, t->shadow, t->light);
        bevel(fb, inset(r, 1), t->dark, t->face);
    } else {
        bevel(fb, r, t->light, t->dark);
        bevel(fb, inset(r, 1), t->face, t->shadow);
    }
}

GuiRect gui_close_box(GuiRect w)
{
    return (GuiRect){ (int16_t)(w.x + w.w - 21), (int16_t)(w.y + 4), 15, 14 };
}

static void cross(Framebuffer *fb, GuiRect r, uint8_t c)
{
    int x0 = r.x + 4, y0 = r.y + 3, x1 = r.x + r.w - 5, y1 = r.y + r.h - 4;
    for (int d = 0; d < 2; d++) {
        fb_line(fb, (int16_t)(x0 + d), (int16_t)y0, (int16_t)(x1 + d), (int16_t)y1, c);
        fb_line(fb, (int16_t)(x0 + d), (int16_t)y1, (int16_t)(x1 + d), (int16_t)y0, c);
    }
}

void gui_window(Framebuffer *fb, const GuiTheme *t, GuiRect r, const char *title, bool active,
                uint8_t accent)
{
    gui_panel(fb, t, r, false);
    GuiRect bar = { (int16_t)(r.x + 3), (int16_t)(r.y + 3), (uint16_t)(r.w - 6), 16 };
    if (!t->bevels) {
        bar = (GuiRect){ (int16_t)(r.x + 1), (int16_t)(r.y + 1), (uint16_t)(r.w - 2), 19 };
        fb_fill_rect(fb, r.x, (int16_t)(r.y + GUI_TITLE_HEIGHT), r.w, 1, t->frame);
    }
    fill(fb, bar, active ? accent : t->title_inactive);
    uint8_t ink = active ? C_WHITE : t->title_inactive_text;
    text(fb, r.x + 8, r.y + 4, ink, title);

    GuiRect box = gui_close_box(r);
    if (t->bevels) {
        gui_panel(fb, t, box, false);
        cross(fb, box, t->text);
    } else {
        fb_rect(fb, box.x, box.y, box.w, box.h, ink);
        cross(fb, box, ink);
    }
}

void gui_button(Framebuffer *fb, const GuiTheme *t, GuiRect r, const char *label, bool pressed,
                uint8_t accent)
{
    uint8_t ink = t->text;
    int shift = 0;
    if (!t->bevels) {
        fill(fb, r, pressed ? accent : t->face);
        fb_rect(fb, r.x, r.y, r.w, r.h, t->frame);
        if (pressed)
            ink = C_WHITE;
    } else if (pressed) {
        fill(fb, r, t->face);
        bevel(fb, r, t->dark, t->light);
        bevel(fb, inset(r, 1), t->shadow, t->face);
        shift = 1;
    } else {
        gui_panel(fb, t, r, false);
    }
    int w = gfx_text_width(gui_font(), label);
    text(fb, r.x + (r.w - w) / 2 + shift, r.y + (r.h - gui_font()->height) / 2 + shift, ink,
         label);
}

void gui_checkbox(Framebuffer *fb, const GuiTheme *t, int x, int y, const char *label,
                  bool checked)
{
    GuiRect box = { (int16_t)x, (int16_t)y, GUI_CHECK_SIZE, GUI_CHECK_SIZE };
    gui_panel(fb, t, box, true);
    if (checked) {
        for (int d = 0; d < 2; d++) {
            fb_line(fb, (int16_t)(x + 3), (int16_t)(y + 6 + d), (int16_t)(x + 5),
                    (int16_t)(y + 8 + d), t->mark);
            fb_line(fb, (int16_t)(x + 5), (int16_t)(y + 8 + d), (int16_t)(x + 9),
                    (int16_t)(y + 4 + d), t->mark);
        }
    }
    text(fb, x + GUI_CHECK_SIZE + 6, y - 1, t->text, label);
}

void gui_radio(Framebuffer *fb, const GuiTheme *t, int x, int y, const char *label, bool on)
{
    int16_t cx = (int16_t)(x + 6), cy = (int16_t)(y + 6);
    fb_fill_circle(fb, cx, cy, 6, t->field);
    if (t->bevels) {
        // Shaded on the upper left half, lit on the lower right.
        fb_circle(fb, cx, cy, 6, t->light);
        for (int i = -6; i <= 6; i++)
            for (int j = -6; j <= 6; j++) {
                int d = i * i + j * j;
                if (d >= 25 && d <= 42 && i + j <= 0)
                    fb_set_pixel(fb, (int16_t)(cx + i), (int16_t)(cy + j), t->dark);
            }
    } else {
        fb_circle(fb, cx, cy, 6, t->frame);
    }
    if (on)
        fb_fill_circle(fb, cx, cy, 2, t->mark);
    text(fb, x + GUI_CHECK_SIZE + 6, y - 1, t->text, label);
}

enum { KNOB_WIDTH = 10 };

void gui_slider(Framebuffer *fb, const GuiTheme *t, GuiRect r, int value)
{
    GuiRect track = { r.x, (int16_t)(r.y + r.h / 2 - 2), r.w, 5 };
    gui_panel(fb, t, track, true);
    GuiRect knob = { (int16_t)(r.x + value * (r.w - KNOB_WIDTH) / 100), r.y, KNOB_WIDTH, r.h };
    if (t->bevels)
        gui_panel(fb, t, knob, false);
    else
        fill(fb, knob, t->mark);
}

int gui_slider_value(GuiRect r, int x)
{
    int v = (x - r.x - KNOB_WIDTH / 2) * 100 / (r.w - KNOB_WIDTH);
    return v < 0 ? 0 : v > 100 ? 100 : v;
}

void gui_progress(Framebuffer *fb, const GuiTheme *t, GuiRect r, int percent, uint8_t accent)
{
    gui_panel(fb, t, r, true);
    GuiRect in = inset(r, 2);
    in.w = (uint16_t)(in.w * percent / 100);
    fill(fb, in, accent);
}

void gui_list(Framebuffer *fb, const GuiTheme *t, GuiRect r, const char *const *items, int count,
              int selected, uint8_t accent)
{
    gui_panel(fb, t, r, true);
    for (int i = 0; i < count && 2 + (i + 1) * GUI_LIST_ROW <= r.h - 2; i++) {
        int y = r.y + 2 + i * GUI_LIST_ROW;
        bool on = i == selected;
        if (on)
            fb_fill_rect(fb, (int16_t)(r.x + 2), (int16_t)y, (uint16_t)(r.w - 4), GUI_LIST_ROW,
                         accent);
        text(fb, r.x + 6, y + 1, on ? C_WHITE : t->text, items[i]);
    }
}
