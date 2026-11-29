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

// The box, centred on the framebuffer, in the font given. It fits on every
// resolution with every built-in font (33x15 cells).
void setup_draw(Framebuffer *fb, const Font *font, const TerminalSettings *settings);

// Whether a value is one the menu offers (task 4 will check loaded settings
// against it, terminal_set_settings does now).
bool setup_font_ok(uint8_t slot);
bool setup_baud_ok(uint32_t baud);
