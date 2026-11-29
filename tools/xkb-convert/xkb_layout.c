#include "xkb_layout.h"

#include <stdio.h>
#include <string.h>
#include <xkbcommon/xkbcommon-keysyms.h>

// Linux evdev key code for each USB HID key code (the kernel's hid_keyboard
// table in drivers/hid/hid-input.c); 0 = no key. XKB key codes are these + 8.
static const uint8_t hid_to_evdev[LAYOUT_KEYS] = {
    0,   0,   0,   0,   30,  48,  46,  32,  18,  33,  34,  35,  23,  36,  37,  38,    // 0x00
    50,  49,  24,  25,  16,  19,  31,  20,  22,  47,  17,  45,  21,  44,  2,   3,     // 0x10
    4,   5,   6,   7,   8,   9,   10,  11,  28,  1,   14,  15,  57,  12,  13,  26,    // 0x20
    27,  43,  43,  39,  40,  41,  51,  52,  53,  58,  59,  60,  61,  62,  63,  64,    // 0x30
    65,  66,  67,  68,  87,  88,  99,  70,  119, 110, 102, 104, 111, 107, 109, 106,   // 0x40
    105, 108, 103, 69,  98,  55,  74,  78,  96,  79,  80,  81,  75,  76,  77,  71,    // 0x50
    72,  73,  82,  83,  86,  127, 116, 117, 183, 184, 185, 186, 187, 188, 189, 190,   // 0x60
    191, 192, 193, 194, 134, 138, 130, 132, 128, 129, 131, 137, 133, 135, 136, 113,   // 0x70
    115, 114, 0,   0,   0,   121, 0,   89,                                            // 0x80
};

enum {
    EVDEV_OFFSET = 8,
    KC_LEFT_SHIFT = 42 + EVDEV_OFFSET,
    KC_RIGHT_ALT = 100 + EVDEV_OFFSET,
    KC_CAPS_LOCK = 58 + EVDEV_OFFSET,
    KC_NUM_LOCK = 69 + EVDEV_OFFSET,
};

static const struct {
    xkb_keysym_t sym;
    uint16_t mark;
} dead_marks[] = {
    { XKB_KEY_dead_grave, 0x0300 },      { XKB_KEY_dead_acute, 0x0301 },
    { XKB_KEY_dead_circumflex, 0x0302 }, { XKB_KEY_dead_tilde, 0x0303 },
    { XKB_KEY_dead_macron, 0x0304 },     { XKB_KEY_dead_breve, 0x0306 },
    { XKB_KEY_dead_abovedot, 0x0307 },   { XKB_KEY_dead_diaeresis, 0x0308 },
    { XKB_KEY_dead_hook, 0x0309 },       { XKB_KEY_dead_abovering, 0x030A },
    { XKB_KEY_dead_doubleacute, 0x030B }, { XKB_KEY_dead_caron, 0x030C },
    { XKB_KEY_dead_horn, 0x031B },       { XKB_KEY_dead_belowdot, 0x0323 },
    { XKB_KEY_dead_belowcomma, 0x0326 }, { XKB_KEY_dead_cedilla, 0x0327 },
    { XKB_KEY_dead_ogonek, 0x0328 },     { XKB_KEY_dead_stroke, 0x0335 },
    { XKB_KEY_dead_iota, 0x0345 },
};

uint16_t xkb_dead_mark(xkb_keysym_t sym)
{
    for (size_t i = 0; i < sizeof dead_marks / sizeof dead_marks[0]; i++)
        if (dead_marks[i].sym == sym)
            return dead_marks[i].mark;
    return 0;
}

static bool is_dead(xkb_keysym_t sym)
{
    return sym >= XKB_KEY_dead_grave && sym <= XKB_KEY_dead_longsolidusoverlay;
}

uint16_t xkb_char(xkb_keysym_t sym, const char *where)
{
    char name[64];
    if (is_dead(sym)) {
        uint16_t mark = xkb_dead_mark(sym);
        if (mark == 0 && where != nullptr) {
            xkb_keysym_get_name(sym, name, sizeof name);
            fprintf(stderr, "%s: dead key %s has no combining mark, left out\n", where, name);
        }
        return mark;
    }
    uint32_t c = xkb_keysym_to_utf32(sym);
    if (c > 0xFFFF) {
        if (where != nullptr)
            fprintf(stderr, "%s: U+%04X is beyond U+FFFF, left out\n", where, (unsigned)c);
        return 0;
    }
    return (uint16_t)c;
}

typedef struct {
    bool shift, altgr, caps, num;
} Mods;

// The keysym key `kc` gives with these modifiers held and locks on, found
// by pressing the keys on a fresh state, as a keyboard would.
static xkb_keysym_t sym_for(struct xkb_keymap *km, xkb_keycode_t kc, Mods m)
{
    struct xkb_state *st = xkb_state_new(km);
    if (m.caps) {
        xkb_state_update_key(st, KC_CAPS_LOCK, XKB_KEY_DOWN);
        xkb_state_update_key(st, KC_CAPS_LOCK, XKB_KEY_UP);
    }
    if (m.num) {
        xkb_state_update_key(st, KC_NUM_LOCK, XKB_KEY_DOWN);
        xkb_state_update_key(st, KC_NUM_LOCK, XKB_KEY_UP);
    }
    if (m.shift)
        xkb_state_update_key(st, KC_LEFT_SHIFT, XKB_KEY_DOWN);
    if (m.altgr)
        xkb_state_update_key(st, KC_RIGHT_ALT, XKB_KEY_DOWN);
    xkb_keysym_t sym = xkb_state_key_get_one_sym(st, kc);
    xkb_state_unref(st);
    return sym;
}

static uint16_t char_for(struct xkb_keymap *km, xkb_keycode_t kc, Mods m, const char *where)
{
    return xkb_char(sym_for(km, kc, m), where);
}

// Every combination of Shift, AltGr, Caps and Num Lock on key `hid`: does
// layout_char give what XKB gives? Prints the ones that differ when `spec`
// is not null; returns how many.
static int check_key(struct xkb_keymap *km, const char *spec, const KeyLayout *l, int hid)
{
    int differ = 0;
    xkb_keycode_t kc = hid_to_evdev[hid] + EVDEV_OFFSET;
    for (int bits = 0; bits < 16; bits++) {
        Mods m = { bits & 1, bits & 2, bits & 4, bits & 8 };
        if (m.altgr && !l->has_altgr)
            continue;
        uint16_t want = char_for(km, kc, m, nullptr);
        uint8_t mods = (uint8_t)((m.shift ? LAYOUT_MOD_LSHIFT : 0) | (m.altgr ? LAYOUT_MOD_RALT : 0));
        uint8_t locks = (uint8_t)((m.caps ? LAYOUT_LOCK_CAPS : 0) | (m.num ? LAYOUT_LOCK_NUM : 0));
        uint16_t got = layout_char(l, (uint8_t)hid, mods, locks);
        if (got == want)
            continue;
        differ++;
        if (spec != nullptr)
            fprintf(stderr, "%s: key 0x%02X <%s>%s%s%s%s: XKB U+%04X, card U+%04X\n", spec, hid,
                    xkb_keymap_key_get_name(km, kc), m.shift ? " Shift" : "",
                    m.altgr ? " AltGr" : "", m.caps ? " Caps" : "", m.num ? " Num" : "", want, got);
    }
    return differ;
}

static int check(struct xkb_keymap *km, const char *spec, const KeyLayout *l)
{
    int differ = 0;
    for (int hid = 0; hid < LAYOUT_KEYS; hid++)
        if (hid_to_evdev[hid] != 0)
            differ += check_key(km, spec, l, hid);
    return differ;
}

static void fill(struct xkb_keymap *km, const char *spec, KeyLayout *out)
{
    xkb_keysym_t ralt = sym_for(km, KC_RIGHT_ALT, (Mods){});
    out->has_altgr = ralt == XKB_KEY_ISO_Level3_Shift;
    for (int hid = 0; hid < LAYOUT_KEYS; hid++) {
        if (hid_to_evdev[hid] == 0)
            continue;
        xkb_keycode_t kc = hid_to_evdev[hid] + EVDEV_OFFSET;
        char where[96];
        snprintf(where, sizeof where, "%s key 0x%02X <%s>", spec, hid,
                 xkb_keymap_key_get_name(km, kc) ? xkb_keymap_key_get_name(km, kc) : "?");
        uint16_t *c = out->chars[hid];
        uint16_t plain = char_for(km, kc, (Mods){}, where);
        uint16_t shift = char_for(km, kc, (Mods){ .shift = true }, where);
        uint16_t num = char_for(km, kc, (Mods){ .num = true }, where);
        uint16_t caps = char_for(km, kc, (Mods){ .caps = true }, where);
        if (num != plain) {
            out->kind[hid] = KEY_KEYPAD;
            c[0] = plain;
            c[1] = num;
            continue;   // no AltGr levels on the keypad
        }
        c[0] = plain;
        c[1] = shift;
        if (out->has_altgr) {
            c[2] = char_for(km, kc, (Mods){ .altgr = true }, where);
            c[3] = char_for(km, kc, (Mods){ .shift = true, .altgr = true }, where);
        }
        if (caps != plain && caps == shift) {
            // Does Caps Lock act on the AltGr levels too? Take the kind XKB
            // agrees with.
            out->kind[hid] = KEY_SEMIALPHA;
            int semi = check_key(km, nullptr, out, hid);
            out->kind[hid] = KEY_ALPHA;
            if (check_key(km, nullptr, out, hid) > semi)
                out->kind[hid] = KEY_SEMIALPHA;
        }
    }
}

bool xkb_layout_read(struct xkb_context *ctx, const char *layout, const char *variant,
                     const char *name, KeyLayout *out)
{
    struct xkb_rule_names names = {
        .rules = "evdev", .model = "pc105", .layout = layout, .variant = variant,
    };
    struct xkb_keymap *km = xkb_keymap_new_from_names(ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    char spec[64];
    snprintf(spec, sizeof spec, "%s%s%s%s", layout, *variant ? "(" : "", variant,
             *variant ? ")" : "");
    if (km == nullptr) {
        fprintf(stderr, "xkb-convert: can't compile XKB layout %s\n", spec);
        return false;
    }
    memset(out, 0, sizeof *out);
    out->name = name;
    fill(km, spec, out);
    int differ = check(km, spec, out);
    if (differ > 0)
        fprintf(stderr, "%s: %d key/modifier combinations differ from XKB\n", spec, differ);
    xkb_keymap_unref(km);
    return true;
}
