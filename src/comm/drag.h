// Move by dragging (gui.md § Input and focus): a left press on a frame's
// move zone hands the window to the card, which moves it with the pointer,
// at most once per VSync (copying its pixels, gui_configure), until the
// left button comes up. The card then sends "configured" if the window
// ended somewhere else than where it started. Esc cancels: the window goes
// back and nothing is sent. From the press until every button is up the
// card sends no mouse events (input_events.c drops them).
#pragma once

#include <stdint.h>

// No drag (comm_core_init, entering GUI mode).
void drag_reset(void);

// A left press on window's move zone, the pointer at (x, y) on screen.
void drag_start(uint16_t window, int x, int y);

// The window follows the pointer (from drag_start to the release or Esc):
// Esc is the drag's.
bool drag_moving(void);

// The pointer moved to (x, y) on screen.
void drag_pointer(int x, int y);

// Moves the window to where the pointer has taken it, unless it moved
// already during this VSync. Called on every pass of the card's loop.
void drag_step(void);

// The left button came up at (x, y): "configured" if the window ends
// elsewhere than it started, then the last move. Ends the drag.
void drag_release(int x, int y);

// Esc: the window goes back to where the drag started. Ends the drag.
void drag_cancel(void);
