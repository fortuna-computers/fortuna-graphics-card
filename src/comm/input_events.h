// Core 0: turns the input module's events into protocol events for the host
// (protocol.md § Events). Mouse-motion events are only sent while the host
// has turned them on for window 0, the screen (command 0x96, off by default); consecutive motions
// waiting in the input queue are merged into one, so a busy Core 0 sends
// fewer, larger moves rather than falling behind.
#pragma once

// Back to the defaults: motion events off (comm_core_init).
void input_events_reset(void);

// Command 0x96 on window 0.
void input_events_set_motion(bool on);

// Moves every event waiting in the input queue to the event queue.
void input_events_forward(void);
