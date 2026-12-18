// Event queue and event stream (protocol.md § Events).
//
// Events wait back to back in a byte ring of FORTUNA_EVENT_QUEUE_BYTES (CMake,
// 8 KB by default); when an event doesn't fit, the oldest events that aren't
// Exposes are dropped until it does (gui.md: an Expose is never lost). Only
// when nothing but Exposes is left does the oldest Expose go (logged); GUI
// mode avoids that by checking events_room first (gui_commands.c). The transport pulls the queue out one byte at a time as the
// event stream: events back-to-back, 0xFF when there is nothing to send.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef FORTUNA_EVENT_QUEUE_BYTES
#define FORTUNA_EVENT_QUEUE_BYTES 8192
#endif

#define EVENT_MAX_SIZE 243   // screenshot chunk: type, flags, length + 240 bytes
#define EVENT_IDLE 0xFF

// Event types (first byte of an event; 255 is never used).
enum {
    EVENT_KEYBOARD = 0,
    EVENT_MOUSE_BUTTON = 1,
    EVENT_MOUSE_MOTION = 2,
    EVENT_INFO = 3,
    EVENT_ECHO = 4,
    EVENT_EXPOSE = 5,
    EVENT_CONFIGURED = 6,
    EVENT_RESIZE_REQUESTED = 7,
    EVENT_FRAME_BUTTON = 8,
    EVENT_FOCUS_CHANGED = 9,
    EVENT_SCREENSHOT = 10,
    EVENT_FRAME_SHOWN = 11,
    EVENT_ASPECT_CHANGED = 12,
};

enum { EVENT_INFO_SIZE = 22, EVENT_EXPOSE_SIZE = 14, EVENT_CONFIGURED_SIZE = 12, EVENT_RESIZE_REQUESTED_SIZE = 12,
       EVENT_FRAME_BUTTON_SIZE = 6, EVENT_FOCUS_CHANGED_SIZE = 6, EVENT_FRAME_SHOWN_SIZE = 6,
       EVENT_ASPECT_CHANGED_SIZE = 3 };

// Window parts (mouse and Expose events).
enum { EVENT_PART_CLIENT = 0, EVENT_PART_FRAME = 1 };

// Second byte of an event: pressed in bit 4, modifiers in bits 3..0 (mouse
// buttons: double click in bit 5, input_events.c).
static inline uint8_t event_flags(bool pressed, uint8_t modifiers)
{
    return (uint8_t)((pressed ? 0x10 : 0) | (modifiers & 0x0F));
}

void events_reset(void);

// Queues one event (type byte first). Returns false, after logging, if the
// event is shorter than 2 bytes or too long; when the ring is full, the
// oldest events are dropped to make room.
bool event_push(const uint8_t *bytes, size_t len);

// Bytes free for new events without losing an Expose: free space plus what
// the other events take. An event of n bytes uses n + 1 (its length byte).
size_t events_room(void);

// Removes the queued events tagged with this window (every type but info
// and echo): a destroyed window's.
void events_drop_window(uint16_t window);

// Removes the queued Exposes of this window; returns how many.
int events_drop_exposes(uint16_t window);

// Next byte of the event stream (EVENT_IDLE when nothing is pending).
uint8_t event_stream_next(void);

// True while any event, or part of one, is still to be sent (interrupt pin).
bool events_pending(void);

// Events dropped because the queue was full, since the last call.
uint32_t events_take_dropped(void);
