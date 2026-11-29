// The GUI section's widgets: window frames, buttons, check boxes, radio
// buttons, a slider, a progress bar and a list, drawn with the card's shapes
// and fonts in one of two looks (a GuiTheme). Only page_gui.c uses them.
#pragma once

#include "fonts/font.h"
#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Colors of a look. `bevels` picks the drawing: lit and shaded edges
// (light, shadow, dark) or flat faces with a one-pixel `frame`.
typedef struct {
    const char *name;
    bool bevels;
    uint8_t desktop, desktop_dots;
    uint8_t menubar, menubar_text;
    uint8_t face, text, heading, dim_text;
    uint8_t light, shadow, dark, frame;
    uint8_t field;                  // inside of boxes, the slider track, the list
    uint8_t mark;                   // check marks, radio dots, the slider's knob
    uint8_t title_inactive, title_inactive_text;
} GuiTheme;

extern const GuiTheme gui_classic;
extern const GuiTheme gui_flat;

// Functions that take an `accent` color use it for the active title bar,
// the selection and the progress; text on it is white.

typedef struct {
    int16_t x, y;
    uint16_t w, h;
} GuiRect;

static inline bool gui_inside(GuiRect r, int x, int y)
{
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

enum {
    GUI_TITLE_HEIGHT = 20,
    GUI_CHECK_SIZE = 13,
    GUI_SLIDER_HEIGHT = 18,
    GUI_LIST_ROW = 16,
};

const Font *gui_font(void);   // widget text: the Fortuna font, 7x14

// A raised panel (window body, button face) or a sunken one (fields).
void gui_panel(Framebuffer *fb, const GuiTheme *t, GuiRect r, bool sunken);

// The window's frame, title bar (accent when active) and close box, and its
// body. gui_close_box gives the close box's rectangle, for clicks.
void gui_window(Framebuffer *fb, const GuiTheme *t, GuiRect r, const char *title, bool active,
                uint8_t accent);
GuiRect gui_close_box(GuiRect window);

void gui_button(Framebuffer *fb, const GuiTheme *t, GuiRect r, const char *label, bool pressed,
                uint8_t accent);
void gui_checkbox(Framebuffer *fb, const GuiTheme *t, int x, int y, const char *label,
                  bool checked);
void gui_radio(Framebuffer *fb, const GuiTheme *t, int x, int y, const char *label, bool on);

// value 0..100; gui_slider_value turns a pointer x into one.
void gui_slider(Framebuffer *fb, const GuiTheme *t, GuiRect r, int value);
int gui_slider_value(GuiRect r, int x);

void gui_progress(Framebuffer *fb, const GuiTheme *t, GuiRect r, int percent, uint8_t accent);

// Rows of GUI_LIST_ROW pixels; `selected` on the accent.
void gui_list(Framebuffer *fb, const GuiTheme *t, GuiRect r, const char *const *items, int count,
              int selected, uint8_t accent);
