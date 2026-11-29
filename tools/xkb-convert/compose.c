#include "compose.h"

#include "xkb_layout.h"

#include <stdio.h>
#include <stdlib.h>
#include <xkbcommon/xkbcommon-compose.h>

static const char *const LOCALE = "en_US.UTF-8";

// One bit per BMP character: those some built-in layout types.
static uint8_t typeable[0x10000 / 8];

static void mark_typeable(uint16_t c)
{
    typeable[c / 8] |= (uint8_t)(1u << (c % 8));
}

static bool is_typeable(uint16_t c)
{
    return (typeable[c / 8] >> (c % 8)) & 1;
}

// The single BMP character `utf8` holds, or 0 for anything else.
static uint16_t single_char(const char *utf8)
{
    const unsigned char *s = (const unsigned char *)utf8;
    uint32_t c;
    int len;
    if (s[0] < 0x80)
        c = s[0], len = 1;
    else if ((s[0] & 0xE0) == 0xC0)
        c = s[0] & 0x1F, len = 2;
    else if ((s[0] & 0xF0) == 0xE0)
        c = s[0] & 0x0F, len = 3;
    else
        return 0;
    for (int i = 1; i < len; i++) {
        if ((s[i] & 0xC0) != 0x80)
            return 0;
        c = c << 6 | (s[i] & 0x3F);
    }
    return s[len] == 0 ? (uint16_t)c : 0;
}

// Where the card parts from the Compose file (Andre's choice, DECISIONS.md):
// ´ then c gives ç, as Windows' US International and the pt_BR Compose file
// do, instead of ć.
static const LayoutCompose OVERRIDES[] = {
    { 0x0301, 'c', 0x00E7 },
    { 0x0301, 'C', 0x00C7 },
};

static uint16_t overridden(uint16_t mark, uint16_t base, uint16_t result)
{
    for (size_t i = 0; i < sizeof OVERRIDES / sizeof OVERRIDES[0]; i++)
        if (OVERRIDES[i].mark == mark && OVERRIDES[i].base == base)
            return OVERRIDES[i].result;
    return result;
}

static int by_mark_then_base(const void *a, const void *b)
{
    const LayoutCompose *x = a, *y = b;
    if (x->mark != y->mark)
        return x->mark < y->mark ? -1 : 1;
    return x->base < y->base ? -1 : x->base > y->base;
}

bool compose_read(struct xkb_context *ctx, const KeyLayout *layouts, size_t n, ComposeTable *out)
{
    for (size_t i = 0; i < n; i++)
        for (int k = 0; k < LAYOUT_KEYS; k++)
            for (int level = 0; level < 4; level++)
                if (layouts[i].chars[k][level] != 0)
                    mark_typeable(layouts[i].chars[k][level]);

    struct xkb_compose_table *table =
        xkb_compose_table_new_from_locale(ctx, LOCALE, XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (table == nullptr) {
        fprintf(stderr, "xkb-convert: can't read the Compose file for %s\n", LOCALE);
        return false;
    }
    size_t cap = 256;
    out->entries = malloc(cap * sizeof *out->entries);
    out->count = 0;
    struct xkb_compose_table_iterator *it = xkb_compose_table_iterator_new(table);
    struct xkb_compose_table_entry *e;
    while ((e = xkb_compose_table_iterator_next(it)) != nullptr) {
        size_t len;
        const xkb_keysym_t *seq = xkb_compose_table_entry_sequence(e, &len);
        if (len != 2)
            continue;
        uint16_t mark = xkb_dead_mark(seq[0]);
        uint16_t base = xkb_char(seq[1], nullptr);
        uint16_t result = single_char(xkb_compose_table_entry_utf8(e));
        if (mark == 0 || !is_typeable(mark) || base == 0 || !is_typeable(base) || result == 0)
            continue;
        if (out->count == cap)
            out->entries = realloc(out->entries, (cap *= 2) * sizeof *out->entries);
        out->entries[out->count++] = (LayoutCompose){ mark, base, overridden(mark, base, result) };
    }
    xkb_compose_table_iterator_free(it);
    xkb_compose_table_unref(table);

    // Two dead keysyms may share a mark (none do today); keep one.
    qsort(out->entries, out->count, sizeof *out->entries, by_mark_then_base);
    size_t kept = 0;
    for (size_t i = 0; i < out->count; i++) {
        const LayoutCompose *c = &out->entries[i];
        if (kept > 0 && out->entries[kept - 1].mark == c->mark
            && out->entries[kept - 1].base == c->base) {
            if (out->entries[kept - 1].result != c->result)
                fprintf(stderr, "compose: U+%04X U+%04X gives both U+%04X and U+%04X, one kept\n",
                        c->mark, c->base, out->entries[kept - 1].result, c->result);
            continue;
        }
        out->entries[kept++] = *c;
    }
    out->count = kept;
    return true;
}
