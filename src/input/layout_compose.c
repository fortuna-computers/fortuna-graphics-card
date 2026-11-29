#include "layout.h"

uint16_t layout_compose(uint16_t mark, uint16_t base)
{
    size_t lo = 0, hi = layout_compose_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const LayoutCompose *c = &layout_compose_table[mid];
        if (c->mark == mark && c->base == base)
            return c->result;
        if (c->mark < mark || (c->mark == mark && c->base < base))
            lo = mid + 1;
        else
            hi = mid;
    }
    return 0;
}
