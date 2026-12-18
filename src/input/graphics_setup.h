// The setup menu of graphics and GUI mode (Ctrl+F12): a small box with the
// aspect ratio and the keyboard layout, the two settings that matter
// outside the terminal. The terminal's own menu (terminal/setup.h) has them
// too, among the terminal's options.
//
// Like the RAM map (memmap.h) it is Core 1's: the input core hands it every
// key, so it opens whatever Core 0 is doing, and it is a video overlay
// (framebuffer box_overlay.h), so the host's pixels are never touched. While
// it is open every key press is its own and the host gets no key or mouse
// events; keys and buttons held when it opened still send their releases.
// Up/Down pick an item, Left/Right step its value (wrapping around); Esc,
// Enter or Ctrl+F12 close it.
//
// The keyboard layout applies at once (Core 1 translates the keys). The
// aspect ratio applies when the menu closes, on Core 0 (it may change the
// signal, the resolution and the saved settings): Core 0 takes the menu's
// result with graphics_setup_take_result.
#pragma once

#include "framebuffer/framebuffer.h"
#include "output/output.h"

#include <stdint.h>

// Aspect ratio choices, as the terminal's menu has them.
typedef enum {
    GRAPHICS_SETUP_AUTO,   // the monitor's shape from its EDID
    GRAPHICS_SETUP_4_3,
    GRAPHICS_SETUP_16_9,
} GraphicsSetupAspect;

typedef struct {
    GraphicsSetupAspect aspect;
    uint8_t layout;   // index into layouts[]
} GraphicsSetupChoice;

// ---- Core 0 ------------------------------------------------------------

// Every pass: whether Ctrl+F12 opens the menu now (graphics or GUI mode;
// not terminal mode, whose menu is the terminal's, nor the demo), the
// values the menu starts from when it opens, and what Auto gives (its
// label: "Auto (16:9)").
void graphics_setup_publish(bool allowed, GraphicsSetupChoice now, OutputAspect automatic);

// The menu closed since the last call: its values. False when it hasn't.
bool graphics_setup_take_result(GraphicsSetupChoice *out);

// ---- Core 1 ------------------------------------------------------------

// For every key event the RAM map didn't take (modifiers: INPUT_MOD_*).
// Opens the menu on Ctrl+F12 over fb's screen when Core 0 allows it; while
// it is open, drives it. Returns true when the event belongs to the menu and
// must not be passed on.
bool graphics_setup_key(Framebuffer *fb, uint8_t hid, bool pressed, uint8_t modifiers);

bool graphics_setup_is_open(void);

// Closes the menu, if open (no result), and forgets the keys it held.
void graphics_setup_reset(void);
