// Keyboard layouts: the character a key gives, by USB HID key code, at four
// levels (normal, Shift, AltGr, Shift+AltGr). Tables are plain data in flash,
// generated from Linux XKB layouts by tools/xkb-convert (`make layouts`) into
// src/input/layouts/.
//
// Dead keys: a dead key's character is the combining mark of its accent
// (dead_acute = U+0301), which no real key types. What a mark followed by
// another character gives comes from one table shared by all layouts, taken
// from the XKB Compose file.
#pragma once

#include "input/layouts/layout_count.h"   // LAYOUT_COUNT, written by xkb-convert

#include <stddef.h>
#include <stdint.h>

#define LAYOUT_KEYS 0x88   // HID 0x00-0x87 (0x87 = ABNT2's /? key)

// How the lock keys act on a key.
typedef enum : uint8_t {
    KEY_PLAIN,    // Caps Lock and Num Lock don't apply
    KEY_ALPHA,    // Caps Lock acts as Shift
    KEY_SEMIALPHA,   // Caps Lock acts as Shift, but not with AltGr
    KEY_KEYPAD,   // level 1 with Num Lock on and Shift up, else 0; AltGr doesn't apply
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

// One dead-key composition: mark, then base, gives result.
typedef struct {
    uint16_t mark, base, result;
} LayoutCompose;

// Built-in layouts, US first (the default).
extern const KeyLayout *const layouts[LAYOUT_COUNT];

// Sorted by mark, then base (layout_compose searches it).
extern const LayoutCompose layout_compose_table[];
extern const size_t layout_compose_count;

// True for the characters dead keys give: the combining diacritical marks.
static inline bool layout_is_dead(uint16_t ch)
{
    return ch >= 0x0300 && ch <= 0x036F;
}

// What dead key `mark` followed by `base` gives, or 0 when they don't
// combine. base may be a mark too (the same dead key twice gives the
// spacing accent).
uint16_t layout_compose(uint16_t mark, uint16_t base);

// Character key `hid` gives with modifiers `mods` (LAYOUT_MOD_*) held and
// locks `locks` (LAYOUT_LOCK_*) on, or 0. Ctrl, Alt and Super don't change it.
// The kinds follow XKB's key types (FOUR_LEVEL_ALPHABETIC, _SEMIALPHABETIC,
// KEYPAD); xkb-convert
// reports every key where an XKB layout differs from it.
uint16_t layout_char(const KeyLayout *l, uint8_t hid, uint8_t mods, uint8_t locks);
