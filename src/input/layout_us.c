// US layout (XKB "us" on a pc105 keyboard), written by hand until the layout
// converter (task 12.3) generates tables. Control characters follow XKB's
// keysym-to-Unicode mapping: Enter = CR, Backspace = BS, Tab, Escape,
// Delete = DEL. Keys left out (F1, arrows, modifiers...) have no character.
#include "layout.h"

#define LETTER(lower) { lower, lower - 'a' + 'A' }

const KeyLayout layout_us = {
    .name = "us",
    .has_altgr = false,
    .chars = {
        [0x04] = LETTER('a'), [0x05] = LETTER('b'), [0x06] = LETTER('c'), [0x07] = LETTER('d'),
        [0x08] = LETTER('e'), [0x09] = LETTER('f'), [0x0A] = LETTER('g'), [0x0B] = LETTER('h'),
        [0x0C] = LETTER('i'), [0x0D] = LETTER('j'), [0x0E] = LETTER('k'), [0x0F] = LETTER('l'),
        [0x10] = LETTER('m'), [0x11] = LETTER('n'), [0x12] = LETTER('o'), [0x13] = LETTER('p'),
        [0x14] = LETTER('q'), [0x15] = LETTER('r'), [0x16] = LETTER('s'), [0x17] = LETTER('t'),
        [0x18] = LETTER('u'), [0x19] = LETTER('v'), [0x1A] = LETTER('w'), [0x1B] = LETTER('x'),
        [0x1C] = LETTER('y'), [0x1D] = LETTER('z'),

        [0x1E] = { '1', '!' }, [0x1F] = { '2', '@' }, [0x20] = { '3', '#' },
        [0x21] = { '4', '$' }, [0x22] = { '5', '%' }, [0x23] = { '6', '^' },
        [0x24] = { '7', '&' }, [0x25] = { '8', '*' }, [0x26] = { '9', '(' },
        [0x27] = { '0', ')' },

        [0x28] = { '\r', '\r' },   // Enter
        [0x29] = { 0x1B, 0x1B },   // Escape
        [0x2A] = { '\b', '\b' },   // Backspace
        [0x2B] = { '\t', '\t' },   // Tab
        [0x2C] = { ' ', ' ' },
        [0x2D] = { '-', '_' }, [0x2E] = { '=', '+' }, [0x2F] = { '[', '{' },
        [0x30] = { ']', '}' }, [0x31] = { '\\', '|' },
        [0x32] = { '\\', '|' },    // non-US #: the same key as backslash on US
        [0x33] = { ';', ':' }, [0x34] = { '\'', '"' }, [0x35] = { '`', '~' },
        [0x36] = { ',', '<' }, [0x37] = { '.', '>' }, [0x38] = { '/', '?' },

        [0x4C] = { 0x7F, 0x7F },   // Delete

        // Keypad: level 0 = Num Lock off (navigation, no character but
        // Delete), level 1 = Num Lock on.
        [0x54] = { '/', '/' }, [0x55] = { '*', '*' }, [0x56] = { '-', '-' },
        [0x57] = { '+', '+' }, [0x58] = { '\r', '\r' },
        [0x59] = { 0, '1' }, [0x5A] = { 0, '2' }, [0x5B] = { 0, '3' },
        [0x5C] = { 0, '4' }, [0x5D] = { 0, '5' }, [0x5E] = { 0, '6' },
        [0x5F] = { 0, '7' }, [0x60] = { 0, '8' }, [0x61] = { 0, '9' },
        [0x62] = { 0, '0' }, [0x63] = { 0x7F, '.' },

        [0x64] = { '<', '>' },     // the extra key left of Z on pc105
        [0x67] = { '=', '=' },     // keypad =
    },
    .kind = {
        [0x04] = KEY_ALPHA, [0x05] = KEY_ALPHA, [0x06] = KEY_ALPHA, [0x07] = KEY_ALPHA,
        [0x08] = KEY_ALPHA, [0x09] = KEY_ALPHA, [0x0A] = KEY_ALPHA, [0x0B] = KEY_ALPHA,
        [0x0C] = KEY_ALPHA, [0x0D] = KEY_ALPHA, [0x0E] = KEY_ALPHA, [0x0F] = KEY_ALPHA,
        [0x10] = KEY_ALPHA, [0x11] = KEY_ALPHA, [0x12] = KEY_ALPHA, [0x13] = KEY_ALPHA,
        [0x14] = KEY_ALPHA, [0x15] = KEY_ALPHA, [0x16] = KEY_ALPHA, [0x17] = KEY_ALPHA,
        [0x18] = KEY_ALPHA, [0x19] = KEY_ALPHA, [0x1A] = KEY_ALPHA, [0x1B] = KEY_ALPHA,
        [0x1C] = KEY_ALPHA, [0x1D] = KEY_ALPHA,
        [0x59] = KEY_KEYPAD, [0x5A] = KEY_KEYPAD, [0x5B] = KEY_KEYPAD, [0x5C] = KEY_KEYPAD,
        [0x5D] = KEY_KEYPAD, [0x5E] = KEY_KEYPAD, [0x5F] = KEY_KEYPAD, [0x60] = KEY_KEYPAD,
        [0x61] = KEY_KEYPAD, [0x62] = KEY_KEYPAD, [0x63] = KEY_KEYPAD,
    },
};
