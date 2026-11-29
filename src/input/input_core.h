// Shared heart of the input module. Platform code (Core 1) feeds raw device
// reports in; the core moves the pointer (kept on screen, one pixel per
// mouse unit, no acceleration), tracks the keyboard's modifiers and lock
// keys, translates keys with the layout (dead keys included), turns it all into
// events and queues them for Core 0, which sends them to the host
// (comm/input_events.c).
//
// The queue has one producer (Core 1) and one consumer (Core 0) and needs no
// lock. When it is full new events are dropped and counted; Core 0 logs them.
#pragma once

#include "framebuffer/framebuffer.h"
#include "input/layout.h"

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
    INPUT_KEY,
    INPUT_MOUSE_BUTTON,
    INPUT_MOUSE_MOTION,
} InputEventType;

// Protocol modifier bits, carried by every event.
enum {
    INPUT_MOD_SHIFT = 1 << 0,
    INPUT_MOD_CTRL = 1 << 1,
    INPUT_MOD_ALT = 1 << 2,
    INPUT_MOD_SUPER = 1 << 3,
};

typedef struct {
    InputEventType type;
    bool pressed;        // key or button: pressed or released (wheel: always pressed)
    uint8_t modifiers;   // INPUT_MOD_* held when the event happened
    uint8_t hid;         // key events: USB HID key code
    uint16_t ch;         // key events: character from the layout, 0 = none
    uint8_t button;      // button events
    int16_t x, y;        // pointer position after the event, framebuffer pixels
    int16_t dx, dy;      // motion: mouse movement, even where the pointer stopped at an edge
    uint8_t buttons;     // buttons held after the event
} InputEvent;

// Empties the queue and forgets the mouse and keyboard (startup, tests);
// the locks start with Num Lock on. The pointer of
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

// A keyboard was plugged in or the last one unplugged. Unplugging releases
// the keys still held (key events). The lock state is kept for the next one.
void input_keyboard_connected(bool connected);

// One key went down or up (USB HID key code; the modifiers 0xE0-0xE7 too).
// Queues a key event with the character the layout gives (Ctrl, Alt and
// Super don't change it). Dead keys: a dead key's press gives no character;
// the next key's press gives the composed one (dead key + Space or the dead
// key twice: the accent itself), or just its own when the two don't compose.
// Releases give the layout's character, never a composed one. Caps, Num and Scroll Lock toggle on press. A press
// of a key already down, or a release of one that isn't, is ignored: no key
// repeat here (the terminal does that). Codes 0-3 (no key, HID errors) are
// ignored.
void input_key(uint8_t hid, bool pressed);

// Lock state the keyboard LEDs should show (bit 0 Num, 1 Caps, 2 Scroll,
// as the HID LED report). Platforms send it to the keyboard when it changes.
uint8_t input_keyboard_leds(void);

// ---- Core 0 ------------------------------------------------------------

// The layout keys are translated with from now on (one of layouts[]); a
// dead key still waiting is dropped. Until the first call: layouts[0], US.
// Not reset by input_core_init.
void input_set_layout(const KeyLayout *l);

// Takes the oldest queued event; false when there is none.
bool input_next_event(InputEvent *ev);

// Info query, bits 0 and 1 of the device capabilities.
bool input_keyboard_is_connected(void);
bool input_mouse_is_connected(void);

// Events dropped because the queue was full, since the last call.
uint32_t input_take_dropped(void);
