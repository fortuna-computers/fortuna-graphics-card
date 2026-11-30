// Core 0: turns the input module's events into protocol events for the host
// (protocol.md § Events). Mouse-motion events are only sent while the host
// has turned them on (command 0xF1, off by default); consecutive motions
// waiting in the input queue are merged into one, so a busy Core 0 sends
// fewer, larger moves rather than falling behind.
#pragma once

// Back to the defaults: motion events off (comm_core_init).
void input_events_reset(void);

// Command 0xF1.
void input_events_set_motion(bool on);

// Moves every event waiting in the input queue to the event queue, up to the
// RAM map's key (Ctrl+Shift+F12, memmap.h): that one is taken out of the
// queue and not sent, the rest stays queued, and the call returns true.
bool input_events_forward(void);
