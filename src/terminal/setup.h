// The setup menu (task 9.10): a box of settings drawn over the terminal.
// Up/Down pick an item, Left/Right step its value; Esc, Enter or Ctrl+F12
// close it. The menu only edits a TerminalSettings and draws itself; the
// terminal decides when each change takes effect.
#pragma once

#include "fonts/font.h"
#include "framebuffer/framebuffer.h"
#include "input/input_core.h"
#include "terminal.h"

typedef enum {
    SETUP_KEPT,       // nothing changed (or only the item picked)
    SETUP_CHANGED,    // a value in the settings changed
    SETUP_CLOSED,
} SetupResult;

// Starts at the first item.
void setup_open(void);

// A key press while the menu is open (releases are SETUP_KEPT).
SetupResult setup_key(const InputEvent *ev, TerminalSettings *settings);

// Whether the picked item is "Monitor AUTO": the terminal shows the edge
// frame (framebuffer corner_dots.h) while it is, so the monitor's AUTO
// button finds the picture's edges.
bool setup_edge_frame_wanted(void);

// The box's size in cells of the font it is drawn in: it fits on every
// resolution with every built-in font (the smallest screen is 40x15 cells;
// the terminal centres it on the screen, insets or not). It shows 12 items
// at a time; the list scrolls, marked ▲/▼ on the borders.
enum { SETUP_COLS = 33, SETUP_ROWS = 15 };

// The box with its top-left corner at pixel (x, y). The terminal puts it on
// its cell grid, so the cells under it can be left alone while it is open.
void setup_draw(Framebuffer *fb, const Font *font, int x, int y, const TerminalSettings *settings);

// Whether a value is one the menu offers (terminal_set_settings checks
// settings against it, saved ones included).
bool setup_font_ok(uint8_t slot);
bool setup_baud_ok(uint32_t baud);
