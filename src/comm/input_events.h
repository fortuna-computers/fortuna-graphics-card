// Core 0: turns the input module's events into protocol events for the host
// (protocol.md § Events). Outside GUI mode they are all window 0's (the
// screen), and mouse-motion events are only sent while the host has turned
// them on for it (command 0x96, off by default). In GUI mode the card picks
// the window (gui.md § Input and focus): keys go to the focused window, and
// a key's release to its press's; mouse events to the window and part under
// the pointer, in that part's coordinates, except while a button is held
// (the implicit grab: they go where it was pressed); the wheel always to the
// window under the pointer; motion only to windows that asked for it. A
// press raises and focuses its window (gui_press) before its event is sent.
// The second press of a double click carries flags bit 5, in every mode.
// Consecutive motions waiting in the input queue over the same window and
// part are merged into one, so a busy Core 0 sends fewer, larger moves
// rather than falling behind.
#pragma once

#include "input/input_core.h"

// Back to the defaults: motion events off (comm_core_init).
void input_events_reset(void);

// Command 0x96 on window 0 outside GUI mode.
void input_events_set_motion(bool on);

// Forgets the mouse grab and the windows of held keys (entering GUI mode):
// releases then go to the window under the pointer or the focus.
void input_events_forget_windows(void);

// Moves every event waiting in the input queue to the event queue.
void input_events_forward(void);

// Sends one input event as a protocol event (no merging): the demo's
// built-in host feeds its input through here (comm_local_input).
void input_events_send(const InputEvent *ev);
