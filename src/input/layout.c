#include "layout.h"

uint16_t layout_char(const KeyLayout *l, uint8_t hid, uint8_t mods, uint8_t locks)
{
    if (hid >= LAYOUT_KEYS)
        return 0;
    bool shift = (mods & (LAYOUT_MOD_LSHIFT | LAYOUT_MOD_RSHIFT)) != 0;
    if (l->kind[hid] == KEY_ALPHA && (locks & LAYOUT_LOCK_CAPS))
        shift = !shift;
    if (l->kind[hid] == KEY_KEYPAD && (locks & LAYOUT_LOCK_NUM))
        shift = !shift;
    bool altgr = l->has_altgr && (mods & LAYOUT_MOD_RALT);
    return l->chars[hid][(altgr ? 2 : 0) + (shift ? 1 : 0)];
}
