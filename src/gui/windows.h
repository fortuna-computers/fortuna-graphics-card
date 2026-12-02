// GUI mode's window table (doc/modules/gui.md): the windows the host's
// window manager drives, the drawing target, and what needs repainting.
// Knows nothing about command bytes or events: src/comm/gui_commands.c turns
// commands into these calls and exposures into Expose events.
//
// Task 17.2: the root (window 0) and the target only. Windows, visible
// regions and clipping come in task 17.3.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

#ifndef FORTUNA_GUI_MAX_WINDOWS
#define FORTUNA_GUI_MAX_WINDOWS 32
#endif

static_assert(FORTUNA_GUI_MAX_WINDOWS >= 1 && FORTUNA_GUI_MAX_WINDOWS <= 255,
              "FORTUNA_GUI_MAX_WINDOWS counts the root and must fit the info query's byte");

enum {
    GUI_ROOT = 0,
    GUI_ROOT_BACKGROUND = 0,   // black; no command can change it
};

typedef enum { GUI_PART_CLIENT = 0, GUI_PART_FRAME = 1 } GuiPart;

typedef struct {
    int16_t x, y;
    uint16_t w, h;
} GuiRect;

// An area of a window that needs repainting, already filled with the
// window's background. count: exposures still to come for that window
// (0 = last).
typedef void (*GuiExposeFn)(uint16_t window, GuiPart part, GuiRect area, uint8_t count);

// Enters GUI mode on fb (already switched to its resolution): creates the
// root (the whole screen, insets 0), fills it with its background, targets
// its client area and reports one exposure for it through expose.
void gui_enter(Framebuffer *fb, GuiExposeFn expose);

// Destroys every window (any mode switch). Does nothing outside GUI mode.
void gui_leave(void);

bool gui_active(void);

// Drawing commands then draw into this part of the window. Returns false,
// after logging, when the window doesn't exist or the part is unknown: no
// target is left then.
bool gui_set_target(uint16_t window, GuiPart part);

// Whether a target is set (false: drawing commands are dropped).
bool gui_has_target(void);

// The target part's rectangle on screen; w or h is 0 when it is empty (the
// root's frame), and drawing then touches nothing.
GuiRect gui_target_area(void);
