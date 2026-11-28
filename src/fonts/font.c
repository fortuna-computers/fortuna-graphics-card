#include "font.h"

const uint8_t *font_glyph(const Font *f, uint32_t code_point)
{
    int lo = 0, hi = f->range_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        const FontRange *r = &f->ranges[mid];
        if (code_point < r->first)
            hi = mid - 1;
        else if (code_point - r->first >= r->count)
            lo = mid + 1;
        else
            return &f->glyphs[(r->glyph + (code_point - r->first)) * font_glyph_size(f)];
    }
    return &f->glyphs[f->replacement * font_glyph_size(f)];
}
