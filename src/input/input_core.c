#include "input_core.h"

#include "framebuffer/pointer.h"

#include <stdatomic.h>
#include <stdio.h>

enum {
    QUEUE_SIZE = 64,        // a power of two, so the counters may wrap
    MAX_WHEEL_NOTCHES = 8,  // per report
    HELD_BUTTONS = 1 << INPUT_BUTTON_LEFT | 1 << INPUT_BUTTON_RIGHT | 1 << INPUT_BUTTON_MIDDLE,
};
static_assert((QUEUE_SIZE & (QUEUE_SIZE - 1)) == 0, "QUEUE_SIZE must be a power of two");

// Single-producer, single-consumer ring: Core 1 only writes `head`, Core 0
// only writes `tail`.
static InputEvent queue[QUEUE_SIZE];
static atomic_uint head;
static atomic_uint tail;
static atomic_uint dropped;

static Framebuffer *pointer_fb;
static uint8_t held;   // Core 1 only
static atomic_bool mouse_connected;

void input_core_init(Framebuffer *fb)
{
    pointer_fb = fb;
    held = 0;
    atomic_store(&head, 0);
    atomic_store(&tail, 0);
    atomic_store(&dropped, 0);
    atomic_store(&mouse_connected, false);
    if (fb != nullptr)
        fb_pointer_set_mouse(fb, false);
}

static void push(InputEvent ev)
{
    unsigned h = atomic_load_explicit(&head, memory_order_relaxed);
    unsigned t = atomic_load_explicit(&tail, memory_order_acquire);
    if (h - t == QUEUE_SIZE) {
        atomic_fetch_add_explicit(&dropped, 1, memory_order_relaxed);
        return;
    }
    queue[h % QUEUE_SIZE] = ev;
    atomic_store_explicit(&head, h + 1, memory_order_release);
}

bool input_next_event(InputEvent *ev)
{
    unsigned t = atomic_load_explicit(&tail, memory_order_relaxed);
    unsigned h = atomic_load_explicit(&head, memory_order_acquire);
    if (t == h)
        return false;
    *ev = queue[t % QUEUE_SIZE];
    atomic_store_explicit(&tail, t + 1, memory_order_release);
    return true;
}

uint32_t input_take_dropped(void)
{
    return atomic_exchange_explicit(&dropped, 0, memory_order_relaxed);
}

bool input_mouse_is_connected(void)
{
    return atomic_load_explicit(&mouse_connected, memory_order_relaxed);
}

static void push_button(uint8_t button, bool pressed)
{
    push((InputEvent){
        .type = INPUT_MOUSE_BUTTON,
        .pressed = pressed,
        .button = button,
        .x = pointer_fb->pointer.x,
        .y = pointer_fb->pointer.y,
        .buttons = held,
    });
}

// Button events for every held-button bit that differs from `now`.
static void update_buttons(uint8_t now)
{
    now &= HELD_BUTTONS;
    for (uint8_t b = 0; b < 8; b++) {
        uint8_t bit = (uint8_t)(1u << b);
        if ((held ^ now) & bit) {
            held ^= bit;
            push_button(b, (now & bit) != 0);
        }
    }
}

void input_mouse_connected(bool connected)
{
    if (!connected && pointer_fb != nullptr)
        update_buttons(0);
    if (pointer_fb != nullptr)
        fb_pointer_set_mouse(pointer_fb, connected);
    atomic_store_explicit(&mouse_connected, connected, memory_order_relaxed);
}

void input_mouse_report(int16_t dx, int16_t dy, int8_t wheel, uint8_t buttons)
{
    if (pointer_fb == nullptr) {
        fprintf(stderr, "input: mouse report before input_start, ignored\n");
        return;
    }
    if (dx != 0 || dy != 0) {
        fb_pointer_move(pointer_fb, dx, dy);
        push((InputEvent){
            .type = INPUT_MOUSE_MOTION,
            .x = pointer_fb->pointer.x,
            .y = pointer_fb->pointer.y,
            .dx = dx,
            .dy = dy,
            .buttons = (uint8_t)(buttons & HELD_BUTTONS),
        });
    }
    update_buttons(buttons);

    int notches = wheel < 0 ? -wheel : wheel;
    if (notches > MAX_WHEEL_NOTCHES)
        notches = MAX_WHEEL_NOTCHES;
    for (int i = 0; i < notches; i++)
        push_button(wheel > 0 ? INPUT_BUTTON_WHEEL_UP : INPUT_BUTTON_WHEEL_DOWN, true);
}
