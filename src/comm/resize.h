// Resize by dragging (gui.md § Input and focus): a left press on a frame's
// resize zone (an edge or a corner) makes the card draw a rubber band, the
// outline of the size the window would get (framebuffer band.h, a video
// overlay), which follows the pointer until the left button comes up. The
// card then sends "resize requested" with the band's rectangle, unless it
// is the window's own; the host decides and sends configure. The window
// itself doesn't change. Esc cancels: the band goes and nothing is sent.
// From the press until every button is up the card sends no mouse events
// (input_events.c drops them).
//
// The dragged edges are where the pointer takes them from where they were
// at the press; the others are the window's as it is now (the WM may move
// it meanwhile). The band never gets smaller than the insets plus one
// client pixel each way.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// The framebuffer the band is drawn on (comm_core_init).
void resize_init(Framebuffer *fb);

// No resize, no band (comm_core_init, entering GUI mode).
void resize_reset(void);

// A left press on window's resize zone (action GUI_ZONE_RESIZE_TOP ..
// GUI_ZONE_RESIZE_BOTTOM_RIGHT), the pointer at (x, y) on screen.
void resize_start(uint16_t window, uint8_t action, int x, int y);

// The band follows the pointer (from resize_start to the release or Esc):
// Esc is the resize's.
bool resize_active(void);

// The pointer moved to (x, y) on screen.
void resize_pointer(int x, int y);

// Moves the band to where the pointer and the window now put it; ends the
// resize (band hidden, logged) when the window went away or GUI mode was
// left. Called on every pass of the card's loop, in every mode.
void resize_step(void);

// The left button came up at (x, y): "resize requested" with the band's
// rectangle, unless it is the window's own. Ends the resize.
void resize_release(int x, int y);

// Esc: the band goes, nothing is sent. Ends the resize.
void resize_cancel(void);
