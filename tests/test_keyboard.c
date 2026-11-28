// Keyboard round (tasks 2.1, 2.3, 2.4, parts of 2.7 and 2.8) on the test
// emulator: the US layout and the lock keys (layout.h), the input core's
// keyboard (modifiers, key events, hot-plug, LEDs), and the protocol side
// (key events on the wire, the client's parser, the info query's keyboard
// bit).
#include "check.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "input/input.h"
#include "input/input_core.h"
#include "input/layout.h"
#include "output/output.h"

#include <string.h>

enum {
    KEY_A = 0x04,
    KEY_C = 0x06,
    KEY_1 = 0x1E,
    KEY_ENTER = 0x28,
    KEY_ESCAPE = 0x29,
    KEY_BACKSPACE = 0x2A,
    KEY_TAB = 0x2B,
    KEY_SLASH = 0x38,
    KEY_CAPS_LOCK = 0x39,
    KEY_F1 = 0x3A,
    KEY_SCROLL_LOCK = 0x47,
    KEY_DELETE = 0x4C,
    KEY_UP = 0x52,
    KEY_NUM_LOCK = 0x53,
    KEY_KP_SLASH = 0x54,
    KEY_KP_1 = 0x59,
    KEY_KP_0 = 0x62,
    KEY_KP_DOT = 0x63,
    KEY_LCTRL = 0xE0,
    KEY_LSHIFT = 0xE1,
    KEY_LALT = 0xE2,
    KEY_LSUPER = 0xE3,
    KEY_RSHIFT = 0xE5,
    KEY_RALT = 0xE6,
};

// ---- Layout --------------------------------------------------------------

static uint16_t us(uint8_t hid, uint8_t mods, uint8_t locks)
{
    return layout_char(&layout_us, hid, mods, locks);
}

static void test_us_layout(void)
{
    CHECK(us(KEY_A, 0, 0) == 'a');
    CHECK(us(KEY_A + 25, 0, 0) == 'z');
    CHECK(us(KEY_A, LAYOUT_MOD_LSHIFT, 0) == 'A');
    CHECK(us(KEY_A, LAYOUT_MOD_RSHIFT, 0) == 'A');
    CHECK(us(KEY_1, 0, 0) == '1');
    CHECK(us(KEY_1, LAYOUT_MOD_LSHIFT, 0) == '!');
    CHECK(us(KEY_SLASH, LAYOUT_MOD_RSHIFT, 0) == '?');

    // Ctrl, Alt and Super don't change the character; Right Alt is a plain Alt on US.
    uint8_t others = LAYOUT_MOD_LCTRL | LAYOUT_MOD_RCTRL | LAYOUT_MOD_LALT | LAYOUT_MOD_RALT
                     | LAYOUT_MOD_LSUPER | LAYOUT_MOD_RSUPER;
    CHECK(us(KEY_C, others, 0) == 'c');
    CHECK(us(KEY_C, others | LAYOUT_MOD_LSHIFT, 0) == 'C');

    // Control characters as XKB gives them; keys with none give 0.
    CHECK(us(KEY_ENTER, 0, 0) == '\r');
    CHECK(us(KEY_ESCAPE, 0, 0) == 0x1B);
    CHECK(us(KEY_BACKSPACE, 0, 0) == '\b');
    CHECK(us(KEY_TAB, LAYOUT_MOD_LSHIFT, 0) == '\t');
    CHECK(us(KEY_DELETE, 0, 0) == 0x7F);
    CHECK(us(KEY_F1, 0, 0) == 0);
    CHECK(us(KEY_UP, LAYOUT_MOD_LSHIFT, 0) == 0);
    CHECK(us(KEY_LSHIFT, 0, 0) == 0);
    CHECK(us(LAYOUT_KEYS, 0, 0) == 0);   // past the table
    CHECK(us(0xFF, 0, 0) == 0);
}

static void test_caps_lock(void)
{
    // Caps Lock shifts letters only, and Shift undoes it.
    CHECK(us(KEY_A, 0, LAYOUT_LOCK_CAPS) == 'A');
    CHECK(us(KEY_A, LAYOUT_MOD_LSHIFT, LAYOUT_LOCK_CAPS) == 'a');
    CHECK(us(KEY_1, 0, LAYOUT_LOCK_CAPS) == '1');
    CHECK(us(KEY_SLASH, 0, LAYOUT_LOCK_CAPS) == '/');
    // Num Lock and Scroll Lock don't touch letters.
    CHECK(us(KEY_A, 0, LAYOUT_LOCK_NUM | LAYOUT_LOCK_SCROLL) == 'a');
}

static void test_num_lock(void)
{
    // Num Lock on: digits; off: navigation (no character) but Delete.
    CHECK(us(KEY_KP_1, 0, LAYOUT_LOCK_NUM) == '1');
    CHECK(us(KEY_KP_0, 0, LAYOUT_LOCK_NUM) == '0');
    CHECK(us(KEY_KP_DOT, 0, LAYOUT_LOCK_NUM) == '.');
    CHECK(us(KEY_KP_1, 0, 0) == 0);
    CHECK(us(KEY_KP_DOT, 0, 0) == 0x7F);
    // Shift undoes Num Lock, and brings the digits back with it off.
    CHECK(us(KEY_KP_1, LAYOUT_MOD_LSHIFT, LAYOUT_LOCK_NUM) == 0);
    CHECK(us(KEY_KP_1, LAYOUT_MOD_LSHIFT, 0) == '1');
    // The operators ignore it; Caps Lock leaves the keypad alone.
    CHECK(us(KEY_KP_SLASH, 0, 0) == '/' && us(KEY_KP_SLASH, 0, LAYOUT_LOCK_NUM) == '/');
    CHECK(us(KEY_KP_1, 0, LAYOUT_LOCK_CAPS) == 0);
}

// ---- Input core ------------------------------------------------------------

static Framebuffer input_fb;

static void start_input(void)
{
    fb_free(&input_fb);
    CHECK(fb_set_mode(&input_fb, FB_RES_640X480, false));
    CHECK(input_start(&input_fb));
    input_keyboard_connected(true);
}

static int drain(InputEvent *events, int max)
{
    int n = 0;
    InputEvent ev;
    while (input_next_event(&ev))
        if (n < max)
            events[n++] = ev;
    return n;
}

static bool is_key(const InputEvent *ev, uint8_t hid, bool pressed, uint16_t ch, uint8_t mods)
{
    return ev->type == INPUT_KEY && ev->hid == hid && ev->pressed == pressed && ev->ch == ch
           && ev->modifiers == mods;
}

static void test_key_events(void)
{
    start_input();
    InputEvent ev[8];
    input_key(KEY_A, true);
    input_key(KEY_A, false);
    CHECK(drain(ev, 8) == 2);
    CHECK(is_key(&ev[0], KEY_A, true, 'a', 0));
    CHECK(is_key(&ev[1], KEY_A, false, 'a', 0));

    // Modifier keys send their own events (no character) and set the bits
    // of the events while they're held.
    input_key(KEY_LSHIFT, true);
    input_key(KEY_1, true);
    input_key(KEY_LSHIFT, false);
    input_key(KEY_1, false);
    CHECK(drain(ev, 8) == 4);
    CHECK(is_key(&ev[0], KEY_LSHIFT, true, 0, INPUT_MOD_SHIFT));
    CHECK(is_key(&ev[1], KEY_1, true, '!', INPUT_MOD_SHIFT));
    CHECK(is_key(&ev[2], KEY_LSHIFT, false, 0, 0));
    CHECK(is_key(&ev[3], KEY_1, false, '1', 0));

    // Ctrl+C carries 'c' and the Ctrl bit; both Shifts must go up to clear it.
    input_key(KEY_LCTRL, true);
    input_key(KEY_C, true);
    CHECK(drain(ev, 8) == 2 && is_key(&ev[1], KEY_C, true, 'c', INPUT_MOD_CTRL));
    input_key(KEY_LSHIFT, true);
    input_key(KEY_RSHIFT, true);
    input_key(KEY_LSHIFT, false);
    CHECK(drain(ev, 8) == 3 && ev[2].modifiers == (INPUT_MOD_CTRL | INPUT_MOD_SHIFT));

    // Right Alt is Alt on US (no AltGr); Super has its bit.
    start_input();
    input_key(KEY_RALT, true);
    input_key(KEY_LSUPER, true);
    CHECK(drain(ev, 8) == 2);
    CHECK(ev[0].modifiers == INPUT_MOD_ALT);
    CHECK(ev[1].modifiers == (INPUT_MOD_ALT | INPUT_MOD_SUPER));
    input_key(KEY_LALT, true);
    input_key(KEY_RALT, false);
    CHECK(drain(ev, 8) == 2 && ev[1].modifiers == (INPUT_MOD_ALT | INPUT_MOD_SUPER));
}

static void test_no_repeat_or_stray_keys(void)
{
    start_input();
    InputEvent ev[8];
    input_key(KEY_A, true);
    input_key(KEY_A, true);    // already down: no repeat in the core
    input_key(KEY_C, false);   // never pressed
    input_key(0x00, true);     // no key
    input_key(0x01, true);     // HID "rollover" error
    input_key(0x03, true);
    CHECK(drain(ev, 8) == 1 && is_key(&ev[0], KEY_A, true, 'a', 0));
    input_key(KEY_A, false);
    input_key(KEY_A, false);
    CHECK(drain(ev, 8) == 1);
}

static void test_lock_keys(void)
{
    start_input();
    InputEvent ev[8];
    CHECK(input_keyboard_leds() == LAYOUT_LOCK_NUM);   // Num Lock on at start

    // Toggled on press, not on release; the press itself already sees the new state.
    input_key(KEY_CAPS_LOCK, true);
    CHECK(input_keyboard_leds() == (LAYOUT_LOCK_NUM | LAYOUT_LOCK_CAPS));
    input_key(KEY_CAPS_LOCK, false);
    CHECK(input_keyboard_leds() == (LAYOUT_LOCK_NUM | LAYOUT_LOCK_CAPS));
    input_key(KEY_A, true);
    input_key(KEY_KP_1, true);
    CHECK(drain(ev, 8) == 4);
    CHECK(is_key(&ev[0], KEY_CAPS_LOCK, true, 0, 0));
    CHECK(is_key(&ev[2], KEY_A, true, 'A', 0));
    CHECK(is_key(&ev[3], KEY_KP_1, true, '1', 0));

    input_key(KEY_NUM_LOCK, true);
    input_key(KEY_NUM_LOCK, false);
    input_key(KEY_SCROLL_LOCK, true);
    CHECK(input_keyboard_leds() == (LAYOUT_LOCK_CAPS | LAYOUT_LOCK_SCROLL));
    input_key(KEY_CAPS_LOCK, true);
    CHECK(input_keyboard_leds() == LAYOUT_LOCK_SCROLL);
}

static void test_keyboard_hot_plug(void)
{
    start_input();
    InputEvent ev[8];
    CHECK(input_keyboard_is_connected());
    input_key(KEY_CAPS_LOCK, true);
    input_key(KEY_CAPS_LOCK, false);
    input_key(KEY_LSHIFT, true);
    input_key(KEY_A, true);
    CHECK(drain(ev, 8) == 4);

    // Unplugged with keys held: they are released, so none stays stuck.
    input_keyboard_connected(false);
    CHECK(!input_keyboard_is_connected());
    CHECK(drain(ev, 8) == 2);
    CHECK(is_key(&ev[0], KEY_A, false, 'a', INPUT_MOD_SHIFT));   // Caps + Shift = lowercase
    CHECK(is_key(&ev[1], KEY_LSHIFT, false, 0, 0));

    // Plugged in again: nothing held, the locks kept for its LEDs.
    input_keyboard_connected(true);
    CHECK(input_keyboard_leds() == (LAYOUT_LOCK_NUM | LAYOUT_LOCK_CAPS));
    input_key(KEY_A, false);
    CHECK(drain(ev, 8) == 0);
}

static void test_mouse_events_carry_modifiers(void)
{
    start_input();
    input_mouse_connected(true);
    InputEvent ev[8];
    input_key(KEY_LCTRL, true);
    input_mouse_report(1, 0, 0, 1 << INPUT_BUTTON_LEFT);
    CHECK(drain(ev, 8) == 3);
    CHECK(ev[1].type == INPUT_MOUSE_MOTION && ev[1].modifiers == INPUT_MOD_CTRL);
    CHECK(ev[2].type == INPUT_MOUSE_BUTTON && ev[2].modifiers == INPUT_MOD_CTRL);
}

// ---- Protocol ----------------------------------------------------------------

static Framebuffer card_fb;

static void start_card(void)
{
    fb_free(&card_fb);
    CHECK(fb_set_mode(&card_fb, FB_RES_640X480, false));
    CHECK(output_start(&card_fb));
    CHECK(input_start(&card_fb));
    CHECK(comm_init(&card_fb));
}

// Clocks idle bytes; returns how many came back before the first idle byte.
static size_t receive_bytes(uint8_t *rx, size_t n)
{
    uint8_t idle[256];
    memset(idle, 0xFF, sizeof idle);
    comm_test_transfer(idle, nullptr, 0);   // runs the card: forwards input events
    comm_test_transfer(idle, rx, n);
    size_t len = 0;
    while (len < n && rx[len] != 0xFF)
        len++;
    return len;
}

static void test_key_events_on_the_wire(void)
{
    start_card();
    input_keyboard_connected(true);
    input_key(KEY_LSHIFT, true);
    input_key(KEY_A, true);
    input_key(KEY_F1, true);
    input_key(KEY_LSHIFT, false);

    // header (type 0, pressed bit 4, modifiers), key code, UTF-8 (0 = none).
    uint8_t rx[64];
    size_t len = receive_bytes(rx, sizeof rx);
    const uint8_t expected[] = {
        0x11, KEY_LSHIFT, 0x00,
        0x11, KEY_A, 'A',
        0x11, KEY_F1, 0x00,
        0x00, KEY_LSHIFT, 0x00,
    };
    CHECK(len == sizeof expected && memcmp(rx, expected, sizeof expected) == 0);

    FcParser parser;
    fc_parser_init(&parser);
    FcEvent ev[4];
    int n = 0;
    for (size_t i = 0; i < len; i++)
        if (fc_parser_feed(&parser, rx[i], &ev[n]))
            n++;
    CHECK(n == 4);
    CHECK(ev[1].type == FC_EV_KEYBOARD && ev[1].pressed && ev[1].modifiers == 1);
    CHECK(ev[1].key.hid == KEY_A && ev[1].key.ch == 'A');
    CHECK(ev[2].key.hid == KEY_F1 && ev[2].key.ch == 0);
    CHECK(ev[3].type == FC_EV_KEYBOARD && !ev[3].pressed && ev[3].modifiers == 0);
}

// Characters beyond ASCII can't come from the US layout yet, so the parser
// gets them by hand: 2, 3 and 4 UTF-8 bytes, fed one at a time with idle
// bytes in between, and a stray continuation byte.
static void test_parser_utf8(void)
{
    const uint8_t stream[] = {
        0xFF, 0x10, 0x33, 0xC3, 0xA7,          // U+00E7 c cedilla
        0xFF, 0xFF, 0x05, 0x08, 0xE2, 0x82, 0xAC,   // U+20AC euro, released, Shift+Alt
        0x10, 0x04, 0xF0, 0x9F, 0x98, 0x80,    // U+1F600
        0x10, 0x04, 0x80,                      // invalid lead byte: one byte, U+FFFD
        0x10, 0x2C, ' ',
    };
    FcParser parser;
    fc_parser_init(&parser);
    FcEvent ev[8];
    int n = 0;
    for (size_t i = 0; i < sizeof stream; i++)
        if (fc_parser_feed(&parser, stream[i], &ev[n]))
            n++;
    CHECK(n == 5 && parser.len == 0);
    CHECK(ev[0].type == FC_EV_KEYBOARD && ev[0].key.hid == 0x33 && ev[0].key.ch == 0xE7);
    CHECK(ev[1].key.ch == 0x20AC && !ev[1].pressed && ev[1].modifiers == 0x05);
    CHECK(ev[2].key.ch == 0x1F600);
    CHECK(ev[3].key.ch == 0xFFFD);
    CHECK(ev[4].key.hid == 0x2C && ev[4].key.ch == ' ');
}

static void test_info_keyboard_bit(void)
{
    start_card();
    uint8_t cmd[4];
    uint8_t rx[64];
    FcParser parser;
    FcEvent ev = {};
    for (int connected = 0; connected < 2; connected++) {
        input_keyboard_connected(connected);
        comm_test_transfer(cmd, nullptr, (size_t)fc_info(cmd, sizeof cmd));
        size_t len = receive_bytes(rx, sizeof rx);
        fc_parser_init(&parser);
        bool got = false;
        for (size_t i = 0; i < len; i++)
            got |= fc_parser_feed(&parser, rx[i], &ev);
        CHECK(got && ev.type == FC_EV_INFO && ev.info.keyboard_connected == (connected == 1));
        CHECK(!ev.info.mouse_connected);
    }
}

int main(void)
{
    test_us_layout();
    test_caps_lock();
    test_num_lock();
    test_key_events();
    test_no_repeat_or_stray_keys();
    test_lock_keys();
    test_keyboard_hot_plug();
    test_mouse_events_carry_modifiers();
    test_key_events_on_the_wire();
    test_parser_utf8();
    test_info_keyboard_bit();
    fb_free(&input_fb);
    fb_free(&card_fb);
    return check_exit_code();
}
