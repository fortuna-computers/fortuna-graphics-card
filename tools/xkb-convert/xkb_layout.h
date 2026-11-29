// Reads one XKB layout through libxkbcommon into the card's KeyLayout shape
// (src/input/layout.h), then checks that layout_char, the card's model of
// Shift, AltGr, Caps Lock and Num Lock, gives what XKB gives for every key
// and every combination of the four.
#pragma once

#include "input/layout.h"

#include <xkbcommon/xkbcommon.h>

// The combining mark a dead keysym becomes on the card, or 0 for a dead
// keysym with no mark (logged by the caller).
uint16_t xkb_dead_mark(xkb_keysym_t sym);

// The card's character for a keysym: a dead key's mark, the Unicode
// character up to U+FFFF, or 0 (no character, or one beyond U+FFFF; both
// logged when `where` is not null).
uint16_t xkb_char(xkb_keysym_t sym, const char *where);

// Fills *out from XKB layout `layout` with `variant` (may be empty) on a
// pc105 keyboard; name is the label shown on the card. Prints each key where
// the card's model differs from XKB. Returns false, after logging why, when
// the keymap can't be compiled.
bool xkb_layout_read(struct xkb_context *ctx, const char *layout, const char *variant,
                     const char *name, KeyLayout *out);
