// Keyboard (tasks 2.1, 2.3, 2.4, 2.7 and 2.8) on the test emulator: the
// layouts, lock keys and dead keys (layout.h), the input core's keyboard
// (modifiers, key events, dead keys, hot-plug, LEDs), and the protocol side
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
    return layout_char(layouts[0], hid, mods, locks);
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
    CHECK(us(KEY_TAB, 0, 0) == '\t');
    CHECK(us(KEY_TAB, LAYOUT_MOD_LSHIFT, 0) == 0);   // XKB's ISO_Left_Tab: no character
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
    // Num Lock on: digits; off: navigation (no character), as XKB.
    CHECK(us(KEY_KP_1, 0, LAYOUT_LOCK_NUM) == '1');
    CHECK(us(KEY_KP_0, 0, LAYOUT_LOCK_NUM) == '0');
    CHECK(us(KEY_KP_DOT, 0, LAYOUT_LOCK_NUM) == '.');
    CHECK(us(KEY_KP_1, 0, 0) == 0);
    CHECK(us(KEY_KP_DOT, 0, 0) == 0);
    // Shift undoes Num Lock, but doesn't bring the digits back with it off.
    CHECK(us(KEY_KP_1, LAYOUT_MOD_LSHIFT, LAYOUT_LOCK_NUM) == 0);
    CHECK(us(KEY_KP_1, LAYOUT_MOD_LSHIFT, 0) == 0);
    // The operators ignore it; Caps Lock leaves the keypad alone.
    CHECK(us(KEY_KP_SLASH, 0, 0) == '/' && us(KEY_KP_SLASH, 0, LAYOUT_LOCK_NUM) == '/');
    CHECK(us(KEY_KP_1, 0, LAYOUT_LOCK_CAPS) == 0);
}

static const KeyLayout *layout_named(const char *name)
{
    for (int i = 0; i < LAYOUT_COUNT; i++)
        if (strcmp(layouts[i]->name, name) == 0)
            return layouts[i];
    CHECK(!"no such layout");
    return layouts[0];
}

static uint16_t ch(const char *layout, uint8_t hid, uint8_t mods, uint8_t locks)
{
    return layout_char(layout_named(layout), hid, mods, locks);
}

enum {
    SHIFT = LAYOUT_MOD_LSHIFT,
    ALTGR = LAYOUT_MOD_RALT,
    CAPS = LAYOUT_LOCK_CAPS,
    KEY_Q = 0x14,
    KEY_E = 0x08,
    KEY_Y = 0x1C,
    KEY_Z = 0x1D,
    KEY_2 = 0x1F,
    KEY_3 = 0x20,
    KEY_LBRACKET = 0x2F,
    KEY_SEMICOLON = 0x33,
    KEY_QUOTE = 0x34,
    KEY_INTL_RO = 0x87,   // ABNT2's /? key
};

// The built-in layouts, as XKB has them: spot checks of what makes each one.
static void test_layouts(void)
{
    CHECK(LAYOUT_COUNT == 9 && strcmp(layouts[0]->name, "US") == 0);   // US is the default
    for (int i = 0; i < LAYOUT_COUNT; i++)
        CHECK(layouts[i]->name != nullptr && strlen(layouts[i]->name) <= 14);   // fits the menu
    CHECK(!layout_named("US")->has_altgr && layout_named("German")->has_altgr);

    CHECK(ch("ABNT2", KEY_SEMICOLON, 0, 0) == 0xE7);              // ç
    CHECK(ch("ABNT2", KEY_SEMICOLON, 0, CAPS) == 0xC7);           // Ç
    CHECK(ch("ABNT2", KEY_INTL_RO, 0, 0) == '/' && ch("ABNT2", KEY_INTL_RO, SHIFT, 0) == '?');
    CHECK(ch("ABNT2", KEY_LBRACKET, 0, 0) == 0x0301);             // dead acute
    CHECK(ch("ABNT2", KEY_KP_DOT, 0, LAYOUT_LOCK_NUM) == ',');    // decimal comma
    CHECK(ch("German", KEY_Y, 0, 0) == 'z' && ch("German", KEY_Z, 0, 0) == 'y');
    CHECK(ch("German", KEY_Q, ALTGR, 0) == '@');
    CHECK(ch("German", KEY_E, ALTGR, 0) == 0x20AC);               // €
    CHECK(ch("German", KEY_E, ALTGR, CAPS) == 0x20AC);            // Caps leaves € alone
    CHECK(ch("French", KEY_Q, 0, 0) == 'a' && ch("French", KEY_2, 0, 0) == 0xE9);   // é
    CHECK(ch("UK", KEY_3, SHIFT, 0) == 0xA3);                     // £
    CHECK(ch("US Intl", KEY_QUOTE, 0, 0) == 0x0301);              // dead acute
    CHECK(ch("US Intl", KEY_E, ALTGR, 0) == 0xE9);                // AltGr+e = é
    CHECK(ch("US Intl", KEY_E, ALTGR, CAPS) == 0xC9);             // Caps acts on AltGr: É
    CHECK(ch("US Intl", KEY_E, ALTGR | SHIFT, CAPS) == 0xE9);
}

// The dead-key table: sorted (layout_compose searches it), and composing.
static void test_compose(void)
{
    for (size_t i = 1; i < layout_compose_count; i++) {
        const LayoutCompose *a = &layout_compose_table[i - 1], *b = &layout_compose_table[i];
        CHECK(a->mark < b->mark || (a->mark == b->mark && a->base < b->base));
    }
    for (size_t i = 0; i < layout_compose_count; i++)
        CHECK(layout_is_dead(layout_compose_table[i].mark) && layout_compose_table[i].result != 0);
    CHECK(layout_compose(0x0301, 'a') == 0xE1);     // á
    CHECK(layout_compose(0x0301, 'E') == 0xC9);     // É
    CHECK(layout_compose(0x0303, 'a') == 0xE3);     // ã
    CHECK(layout_compose(0x0303, 'N') == 0xD1);     // Ñ
    CHECK(layout_compose(0x0302, 'o') == 0xF4);     // ô
    CHECK(layout_compose(0x0300, 'a') == 0xE0);     // à
    CHECK(layout_compose(0x0308, 'u') == 0xFC);     // ü
    CHECK(layout_compose(0x0301, ' ') == '\'');    // the en_US Compose file: ' + space = '
    CHECK(layout_compose(0x0301, 0x0301) == 0xB4);  // twice: ´
    CHECK(layout_compose(0x0303, ' ') == '~');
    CHECK(layout_compose(0x0301, 'c') == 0xE7);     // ç, not the Compose file's ć (override)
    CHECK(layout_compose(0x0301, 'C') == 0xC7);     // Ç
    CHECK(layout_compose(0x0301, 'x') == 0);
    CHECK(layout_compose(0x0301, 0) == 0);
    CHECK(layout_compose('a', 'a') == 0);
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
    CHECK(is_key(&ev[3], KEY_1, false, '!', 0));   // the press's character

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

// ABNT2's dead keys through the input core: ´ (0x2F), ~ (0x34; Shift: ^).
static void test_dead_keys(void)
{
    enum { ACUTE = 0x2F, TILDE = 0x34 };
    start_input();
    input_set_layout(layout_named("ABNT2"));
    InputEvent ev[16];

    // The dead key gives no character, press or release; the next press gives
    // the composed one, and so does its release.
    input_key(ACUTE, true);
    input_key(ACUTE, false);
    input_key(KEY_A, true);
    input_key(KEY_A, false);
    CHECK(drain(ev, 16) == 4);
    CHECK(is_key(&ev[0], ACUTE, true, 0, 0) && is_key(&ev[1], ACUTE, false, 0, 0));
    CHECK(is_key(&ev[2], KEY_A, true, 0xE1, 0));
    CHECK(is_key(&ev[3], KEY_A, false, 0xE1, 0));

    // Shift held between: still waiting, and the base is shifted (Ã).
    input_key(TILDE, true);
    input_key(KEY_LSHIFT, true);
    input_key(KEY_A, true);
    input_key(KEY_LSHIFT, false);
    CHECK(drain(ev, 16) == 4 && is_key(&ev[2], KEY_A, true, 0xC3, INPUT_MOD_SHIFT));

    // Caps Lock between: still waiting.
    input_key(KEY_A, false);
    input_key(TILDE, false);
    input_key(ACUTE, true);
    input_key(KEY_CAPS_LOCK, true);
    input_key(KEY_CAPS_LOCK, false);
    input_key(KEY_E, true);
    CHECK(drain(ev, 16) == 6 && is_key(&ev[5], KEY_E, true, 0xC9, 0));   // É (Caps)
    input_key(KEY_E, false);
    input_key(ACUTE, false);
    input_key(KEY_CAPS_LOCK, true);
    input_key(KEY_CAPS_LOCK, false);
    drain(ev, 16);

    drain(ev, 16);
    // Space or the dead key twice: the accent itself.
    input_key(TILDE, true);
    input_key(TILDE, false);
    input_key(0x2C, true);
    CHECK(drain(ev, 16) == 3 && is_key(&ev[2], 0x2C, true, '~', 0));
    input_key(0x2C, false);
    input_key(ACUTE, true);
    input_key(ACUTE, false);
    input_key(ACUTE, true);
    CHECK(drain(ev, 16) == 4 && is_key(&ev[3], ACUTE, true, 0xB4, 0));
    input_key(ACUTE, false);

    drain(ev, 16);
    // A key that doesn't compose: its own character, the accent dropped.
    input_key(ACUTE, true);
    input_key(ACUTE, false);
    input_key(KEY_1, true);
    input_key(KEY_1, false);
    input_key(KEY_A, true);
    CHECK(drain(ev, 16) == 5 && is_key(&ev[2], KEY_1, true, '1', 0));
    CHECK(is_key(&ev[4], KEY_A, true, 'a', 0));
    input_key(KEY_A, false);

    drain(ev, 16);
    // A second dead key that doesn't compose with the first waits instead.
    input_key(ACUTE, true);
    input_key(ACUTE, false);
    input_key(TILDE, true);
    input_key(TILDE, false);
    input_key(KEY_A, true);
    CHECK(drain(ev, 16) == 5 && is_key(&ev[2], TILDE, true, 0, 0));
    CHECK(is_key(&ev[4], KEY_A, true, 0xE3, 0));   // ã
    input_key(KEY_A, false);

    drain(ev, 16);
    // A key with no character (an arrow) drops it.
    input_key(ACUTE, true);
    input_key(ACUTE, false);
    input_key(KEY_UP, true);
    input_key(KEY_UP, false);
    input_key(KEY_A, true);
    CHECK(drain(ev, 16) == 5 && is_key(&ev[4], KEY_A, true, 'a', 0));
    input_key(KEY_A, false);

    drain(ev, 16);
    // Ctrl held: no dead key, no composing.
    input_key(KEY_LCTRL, true);
    input_key(ACUTE, true);
    input_key(ACUTE, false);
    input_key(KEY_LCTRL, false);
    input_key(KEY_A, true);
    CHECK(drain(ev, 16) == 5 && is_key(&ev[1], ACUTE, true, 0, INPUT_MOD_CTRL));
    CHECK(is_key(&ev[4], KEY_A, true, 'a', 0));
    input_key(KEY_A, false);

    drain(ev, 16);
    // A new layout drops a waiting dead key.
    input_key(ACUTE, true);
    input_key(ACUTE, false);
    input_set_layout(layout_named("Portuguese"));
    input_key(KEY_A, true);
    CHECK(drain(ev, 16) == 3 && is_key(&ev[2], KEY_A, true, 'a', 0));
    input_key(KEY_A, false);

    input_set_layout(layouts[0]);
    drain(ev, 16);
}

// AltGr: Right Alt on layouts that have it, not an Alt modifier there.
static void test_altgr(void)
{
    start_input();
    input_set_layout(layout_named("German"));
    InputEvent ev[8];
    input_key(KEY_RALT, true);
    input_key(KEY_Q, true);
    CHECK(drain(ev, 8) == 2 && is_key(&ev[1], KEY_Q, true, '@', 0));
    input_key(KEY_Q, false);
    input_key(KEY_RALT, false);
    input_key(KEY_LALT, true);
    input_key(KEY_Q, true);   // Left Alt is Alt, not AltGr
    CHECK(drain(ev, 8) == 4 && is_key(&ev[3], KEY_Q, true, 'q', INPUT_MOD_ALT));
    input_key(KEY_Q, false);
    input_key(KEY_LALT, false);
    input_set_layout(layouts[0]);
    drain(ev, 8);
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

    // Type 0, flags (pressed bit 4, modifiers), window 0, key code,
    // UTF-8 (0 = none).
    uint8_t rx[64];
    size_t len = receive_bytes(rx, sizeof rx);
    const uint8_t expected[] = {
        0x00, 0x11, 0, 0, KEY_LSHIFT, 0x00,
        0x00, 0x11, 0, 0, KEY_A, 'A',
        0x00, 0x11, 0, 0, KEY_F1, 0x00,
        0x00, 0x00, 0, 0, KEY_LSHIFT, 0x00,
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
    CHECK(ev[1].key.hid == KEY_A && ev[1].key.ch == 'A' && ev[1].window == 0);
    CHECK(ev[2].key.hid == KEY_F1 && ev[2].key.ch == 0);
    CHECK(ev[3].type == FC_EV_KEYBOARD && !ev[3].pressed && ev[3].modifiers == 0);
}

// The parser gets characters beyond ASCII by hand: 2, 3 and 4 UTF-8 bytes, fed one at a time with idle
// bytes in between, and a stray continuation byte.
static void test_parser_utf8(void)
{
    const uint8_t stream[] = {
        0xFF, 0x00, 0x10, 0, 0, 0x33, 0xC3, 0xA7,          // U+00E7 c cedilla
        0xFF, 0xFF, 0x00, 0x05, 0, 0, 0x08, 0xE2, 0x82, 0xAC,   // U+20AC euro, released, Shift+Alt
        0x00, 0x10, 0x34, 0x12, 0x04, 0xF0, 0x9F, 0x98, 0x80,   // U+1F600, window 0x1234
        0x00, 0x10, 0, 0, 0x04, 0x80,          // invalid lead byte: one byte, U+FFFD
        0x00, 0x10, 0, 0, 0x2C, ' ',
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
    CHECK(ev[2].key.ch == 0x1F600 && ev[2].window == 0x1234);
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
    test_layouts();
    test_compose();
    test_key_events();
    test_dead_keys();
    test_altgr();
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
