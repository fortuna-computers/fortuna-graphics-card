// Keyboard layouts: the character a key gives, by USB HID key code, at four
// levels (normal, Shift, AltGr, Shift+AltGr). Tables are plain data in flash;
// US is written by hand (layout_us.c), the others will come from the XKB
// converter (tasks 2.7, 12.3) in this same shape. Dead keys come with 2.7.
#pragma once

#include <stdint.h>

#define LAYOUT_KEYS 0x88   // HID 0x00-0x87 (0x87 = ABNT2's /? key)

// How the lock keys act on a key.
typedef enum : uint8_t {
    KEY_PLAIN,    // Caps Lock and Num Lock don't apply
    KEY_ALPHA,    // Caps Lock acts as Shift
    KEY_KEYPAD,   // Num Lock on acts as Shift (digits); Shift then undoes it
} KeyKind;

typedef struct {
    const char *name;                 // "us"
    bool has_altgr;                   // false: Right Alt is a plain Alt
    uint16_t chars[LAYOUT_KEYS][4];   // Unicode per level; 0 = no character
    KeyKind kind[LAYOUT_KEYS];
} KeyLayout;

// Modifier byte, as in USB HID boot reports: bit n = key 0xE0 + n held.
enum {
    LAYOUT_MOD_LCTRL = 1 << 0,
    LAYOUT_MOD_LSHIFT = 1 << 1,
    LAYOUT_MOD_LALT = 1 << 2,
    LAYOUT_MOD_LSUPER = 1 << 3,
    LAYOUT_MOD_RCTRL = 1 << 4,
    LAYOUT_MOD_RSHIFT = 1 << 5,
    LAYOUT_MOD_RALT = 1 << 6,   // AltGr on layouts that have it
    LAYOUT_MOD_RSUPER = 1 << 7,
};

// Lock state, as in the USB HID LED report.
enum {
    LAYOUT_LOCK_NUM = 1 << 0,
    LAYOUT_LOCK_CAPS = 1 << 1,
    LAYOUT_LOCK_SCROLL = 1 << 2,
};

extern const KeyLayout layout_us;

// Character key `hid` gives with modifiers `mods` (LAYOUT_MOD_*) held and
// locks `locks` (LAYOUT_LOCK_*) on, or 0. Ctrl, Alt and Super don't change it.
uint16_t layout_char(const KeyLayout *l, uint8_t hid, uint8_t mods, uint8_t locks);
