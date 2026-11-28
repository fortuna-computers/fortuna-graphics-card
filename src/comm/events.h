// Event queue and event stream (protocol.md § Events).
//
// Events wait in a queue of FORTUNA_EVENT_QUEUE_SIZE entries (CMake, 64 by
// default); when it is full, the oldest event is dropped. The transport pulls
// the queue out one byte at a time as the event stream: events back-to-back,
// 0xFF when there is nothing to send.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef FORTUNA_EVENT_QUEUE_SIZE
#define FORTUNA_EVENT_QUEUE_SIZE 64
#endif

#define EVENT_MAX_SIZE 19   // info response: 1 header byte + 18 bytes
#define EVENT_IDLE 0xFF

// Event types (top 3 bits of the first byte).
enum {
    EVENT_KEYBOARD = 0,
    EVENT_MOUSE_BUTTON = 1,
    EVENT_MOUSE_MOTION = 2,
    EVENT_INFO = 3,
    EVENT_ECHO = 4,
};

// First byte of an event: type in bits 7..5, pressed in bit 4, modifiers in
// bits 3..0.
static inline uint8_t event_header(uint8_t type, bool pressed, uint8_t modifiers)
{
    return (uint8_t)(type << 5 | (pressed ? 0x10 : 0) | (modifiers & 0x0F));
}

void events_reset(void);

// Queues one event (header byte first). Returns false, after logging, if the
// event is empty or too long; a full queue drops its oldest event instead.
bool event_push(const uint8_t *bytes, size_t len);

// Next byte of the event stream (EVENT_IDLE when nothing is pending).
uint8_t event_stream_next(void);

// True while any event, or part of one, is still to be sent (interrupt pin).
bool events_pending(void);

// Events dropped because the queue was full, since the last call.
uint32_t events_take_dropped(void);
