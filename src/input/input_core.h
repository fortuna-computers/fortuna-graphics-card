// Shared heart of the input module. Platform code (Core 1) feeds raw device
// reports in; the core moves the pointer (kept on screen, one pixel per
// mouse unit, no acceleration), turns the reports into events and queues
// them for Core 0, which sends them to the host (comm/input_events.c).
//
// The queue has one producer (Core 1) and one consumer (Core 0) and needs no
// lock. When it is full new events are dropped and counted; Core 0 logs them.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Mouse buttons: bit n of `buttons` is button n, the same numbers as the
// protocol's mouse-button event (3 and 4 are the wheel, never held).
enum {
    INPUT_BUTTON_LEFT = 0,
    INPUT_BUTTON_RIGHT = 1,
    INPUT_BUTTON_MIDDLE = 2,
    INPUT_BUTTON_WHEEL_UP = 3,
    INPUT_BUTTON_WHEEL_DOWN = 4,
};

typedef enum {
    INPUT_MOUSE_BUTTON,
    INPUT_MOUSE_MOTION,
} InputEventType;

typedef struct {
    InputEventType type;
    bool pressed;        // button: pressed or released (wheel: always pressed)
    uint8_t modifiers;   // protocol bits (Shift, Ctrl, Alt, Super); 0 until the keyboard
    uint8_t button;      // button events
    int16_t x, y;        // pointer position after the event, framebuffer pixels
    int16_t dx, dy;      // motion: mouse movement, even where the pointer stopped at an edge
    uint8_t buttons;     // buttons held after the event
} InputEvent;

// Empties the queue and forgets the mouse (startup, tests). The pointer of
// fb is the one moved.
void input_core_init(Framebuffer *fb);

// ---- Core 1: platform code -> core --------------------------------------

// A mouse was plugged in or the last one unplugged; the pointer shows only
// while one is connected. Unplugging releases the buttons still held (button
// events), so the host never sees one stuck.
void input_mouse_connected(bool connected);

// One mouse report: movement in mouse units (= pixels), wheel notches
// (positive = up) and the buttons held now (bit n = button n; only left,
// right and middle are used). Moves the pointer, then queues a motion event
// (if it moved), button events for each change, and a wheel-button press per
// notch (at most 8 per report).
void input_mouse_report(int16_t dx, int16_t dy, int8_t wheel, uint8_t buttons);

// ---- Core 0 ------------------------------------------------------------

// Takes the oldest queued event; false when there is none.
bool input_next_event(InputEvent *ev);

// Info query, bit 1 of the device capabilities.
bool input_mouse_is_connected(void);

// Events dropped because the queue was full, since the last call.
uint32_t input_take_dropped(void);
