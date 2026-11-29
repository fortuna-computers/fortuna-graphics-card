#include "layout.h"

uint16_t layout_char(const KeyLayout *l, uint8_t hid, uint8_t mods, uint8_t locks)
{
    if (hid >= LAYOUT_KEYS)
        return 0;
    bool shift = (mods & (LAYOUT_MOD_LSHIFT | LAYOUT_MOD_RSHIFT)) != 0;
    if (l->kind[hid] == KEY_KEYPAD)
        return l->chars[hid][(locks & LAYOUT_LOCK_NUM) && !shift ? 1 : 0];
    bool altgr = l->has_altgr && (mods & LAYOUT_MOD_RALT);
    bool caps_applies = l->kind[hid] == KEY_ALPHA || (l->kind[hid] == KEY_SEMIALPHA && !altgr);
    if (caps_applies && (locks & LAYOUT_LOCK_CAPS))
        shift = !shift;
    return l->chars[hid][(altgr ? 2 : 0) + (shift ? 1 : 0)];
}
