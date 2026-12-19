#include "input_core.h"

#include "framebuffer/pointer.h"
#include "graphics_setup.h"
#include "layout.h"
#include "memmap/memmap.h"

#include <stdatomic.h>
#include <stdio.h>

enum {
    QUEUE_SIZE = 64,        // a power of two, so the counters may wrap
    MAX_WHEEL_NOTCHES = 8,  // per report
    HELD_BUTTONS = 1 << INPUT_BUTTON_LEFT | 1 << INPUT_BUTTON_RIGHT | 1 << INPUT_BUTTON_MIDDLE,
    FIRST_KEY = 0x04,           // 0x00 = no key, 0x01-0x03 = HID error codes
    FIRST_MODIFIER_KEY = 0xE0,  // 0xE0-0xE7: Ctrl, Shift, Alt, Super (left, then right)
    LAST_MODIFIER_KEY = 0xE7,
    KEY_CAPS_LOCK = 0x39,
    KEY_SCROLL_LOCK = 0x47,
    KEY_NUM_LOCK = 0x53,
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
static uint8_t buttons_sent;   // held buttons whose press was sent (not while the setup menu was open)
static atomic_bool mouse_connected;

// Keyboard, Core 1 only but for the atomics.
static const KeyLayout *_Atomic layout;   // set by Core 0; null = layouts[0]
static const KeyLayout *dead_layout;      // the layout `dead` was typed on
static uint16_t dead;                     // dead key waiting for the next key (its mark), or 0
static uint8_t keys_down[256 / 8];   // bit per HID code
static uint16_t press_chars[256];    // per HID code: the character its press gave, for the release
static uint8_t key_mods;             // LAYOUT_MOD_*: the modifier keys held
static atomic_uchar locks;           // LAYOUT_LOCK_*
static atomic_bool keyboard_connected;

void input_core_init(Framebuffer *fb)
{
    pointer_fb = fb;
    memmap_reset();
    graphics_setup_reset();
    held = 0;
    buttons_sent = 0;
    atomic_store(&head, 0);
    atomic_store(&tail, 0);
    atomic_store(&dropped, 0);
    atomic_store(&mouse_connected, false);
    for (size_t i = 0; i < sizeof keys_down; i++)
        keys_down[i] = 0;
    for (size_t i = 0; i < 256; i++)
        press_chars[i] = 0;
    key_mods = 0;
    dead = 0;
    atomic_store(&locks, LAYOUT_LOCK_NUM);
    atomic_store(&keyboard_connected, false);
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

bool input_keyboard_is_connected(void)
{
    return atomic_load_explicit(&keyboard_connected, memory_order_relaxed);
}

uint8_t input_keyboard_leds(void)
{
    return atomic_load_explicit(&locks, memory_order_relaxed);
}

void input_set_layout(const KeyLayout *l)
{
    atomic_store_explicit(&layout, l, memory_order_release);
}

static const KeyLayout *current_layout(void)
{
    const KeyLayout *l = atomic_load_explicit(&layout, memory_order_acquire);
    return l != nullptr ? l : layouts[0];
}

// Protocol modifier bits from the modifier keys held. Right Alt is AltGr on
// layouts that have one, and then not Alt.
static uint8_t modifiers(void)
{
    uint8_t alt = LAYOUT_MOD_LALT | (current_layout()->has_altgr ? 0 : LAYOUT_MOD_RALT);
    return (uint8_t)((key_mods & (LAYOUT_MOD_LSHIFT | LAYOUT_MOD_RSHIFT) ? INPUT_MOD_SHIFT : 0)
                     | (key_mods & (LAYOUT_MOD_LCTRL | LAYOUT_MOD_RCTRL) ? INPUT_MOD_CTRL : 0)
                     | (key_mods & alt ? INPUT_MOD_ALT : 0)
                     | (key_mods & (LAYOUT_MOD_LSUPER | LAYOUT_MOD_RSUPER) ? INPUT_MOD_SUPER : 0));
}

static bool key_is_down(uint8_t hid)
{
    return (keys_down[hid / 8] >> (hid % 8)) & 1;
}

static void toggle_lock(uint8_t hid)
{
    uint8_t lock = hid == KEY_CAPS_LOCK ? LAYOUT_LOCK_CAPS
                 : hid == KEY_NUM_LOCK ? LAYOUT_LOCK_NUM
                 : hid == KEY_SCROLL_LOCK ? LAYOUT_LOCK_SCROLL
                 : 0;
    if (lock != 0)
        atomic_fetch_xor_explicit(&locks, lock, memory_order_relaxed);
}

static bool is_modifier_or_lock(uint8_t hid)
{
    return (hid >= FIRST_MODIFIER_KEY && hid <= LAST_MODIFIER_KEY) || hid == KEY_CAPS_LOCK
           || hid == KEY_NUM_LOCK || hid == KEY_SCROLL_LOCK;
}

// The character a key press gives, dead keys applied: a dead key gives none
// and waits; the next key gives what the two compose to, or its own
// character when they don't (the accent is dropped, as XKB does; a second
// dead key waits in its place). Modifier and lock keys leave a waiting dead
// key alone; Ctrl or Alt held drops it.
static uint16_t press_char(uint8_t hid, uint16_t ch)
{
    if (is_modifier_or_lock(hid))
        return ch;
    uint16_t waiting = dead;
    dead = 0;
    if (modifiers() & (INPUT_MOD_CTRL | INPUT_MOD_ALT))
        return layout_is_dead(ch) ? 0 : ch;
    if (waiting != 0 && ch != 0) {
        uint16_t composed = layout_compose(waiting, ch);
        if (composed != 0)
            return composed;
    }
    if (layout_is_dead(ch)) {
        dead = ch;
        return 0;
    }
    return ch;
}

void input_key(uint8_t hid, bool pressed)
{
    if (hid < FIRST_KEY || key_is_down(hid) == pressed)
        return;
    keys_down[hid / 8] ^= (uint8_t)(1u << (hid % 8));
    if (hid >= FIRST_MODIFIER_KEY && hid <= LAST_MODIFIER_KEY)
        key_mods ^= (uint8_t)(1u << (hid - FIRST_MODIFIER_KEY));
    if (pressed)
        toggle_lock(hid);
    const KeyLayout *l = current_layout();
    if (l != dead_layout) {   // a new layout: a dead key typed on the old one is dropped
        dead_layout = l;
        dead = 0;
    }
    // A release gives what its press gave (Shift let go first: 'A' both
    // times; composed: á both times), so the host can pair them.
    uint16_t ch;
    if (pressed) {
        ch = press_char(hid, layout_char(l, hid, key_mods, input_keyboard_leds()));
        press_chars[hid] = ch;
    } else {
        ch = press_chars[hid];
        press_chars[hid] = 0;
    }
    // The RAM map (Ctrl+Shift+F12) and graphics mode's setup menu (Ctrl+F12)
    // are Core 1's own: their keys stop here. An open menu takes every key
    // first, so the map can't open over it.
    if (!graphics_setup_is_open() && memmap_key(pointer_fb, hid, pressed, modifiers()))
        return;
    if (graphics_setup_key(pointer_fb, hid, pressed, modifiers()))
        return;
    push((InputEvent){
        .type = INPUT_KEY,
        .pressed = pressed,
        .modifiers = modifiers(),
        .hid = hid,
        .ch = ch,
    });
}

void input_keyboard_connected(bool connected)
{
    if (!connected)
        for (int hid = FIRST_KEY; hid < 256; hid++)
            input_key((uint8_t)hid, false);
    atomic_store_explicit(&keyboard_connected, connected, memory_order_relaxed);
}

// While graphics mode's setup menu is open the mouse is the menu's (it
// ignores it): presses and motion are dropped, and only the releases of
// buttons whose press was sent go through.
static void push_button(uint8_t button, bool pressed)
{
    uint8_t bit = (uint8_t)(1u << button);
    if (graphics_setup_is_open() && (pressed || !(buttons_sent & bit)))
        return;
    if (bit & HELD_BUTTONS) {
        if (pressed)
            buttons_sent |= bit;
        else
            buttons_sent &= (uint8_t)~bit;
    }
    push((InputEvent){
        .type = INPUT_MOUSE_BUTTON,
        .pressed = pressed,
        .modifiers = modifiers(),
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
        if (!graphics_setup_is_open()) {   // the setup menu's mouse
            push((InputEvent){
                .type = INPUT_MOUSE_MOTION,
                .modifiers = modifiers(),
                .x = pointer_fb->pointer.x,
                .y = pointer_fb->pointer.y,
                .dx = dx,
                .dy = dy,
                .buttons = (uint8_t)(buttons & HELD_BUTTONS),
            });
        }
    }
    update_buttons(buttons);

    int notches = wheel < 0 ? -wheel : wheel;
    if (notches > MAX_WHEEL_NOTCHES)
        notches = MAX_WHEEL_NOTCHES;
    for (int i = 0; i < notches; i++)
        push_button(wheel > 0 ? INPUT_BUTTON_WHEEL_UP : INPUT_BUTTON_WHEEL_DOWN, true);
}
