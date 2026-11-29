#include "api_art.h"

#include "fonts/fvf.h"
#include "images/fvb.h"

#include <string.h>

const Sprite art_rocket = { 16, 16, {
    ".......ff.......",
    "......f77f......",
    ".....f7777f.....",
    ".....f7337f.....",
    ".....f7337f.....",
    ".....f7777f.....",
    ".....ffffff.....",
    ".....ffffff.....",
    "....8ffffff8....",
    "...88ffffff88...",
    "..888ffffff888..",
    "..88.ffffff.88..",
    ".....8.ee.8.....",
    ".......ee.......",
    "......ceec......",
    ".......cc.......",
} };

const Sprite art_heart = { 8, 8, {
    ".88..88.",
    "8dd88dd8",
    "8dd88888",
    "88888888",
    ".888888.",
    "..8888..",
    "...88...",
    "........",
} };

uint8_t sprite_pixel(const Sprite *s, int x, int y)
{
    char c = s->rows[y][x];
    if (c >= '0' && c <= '9')
        return (uint8_t)(c - '0');
    if (c >= 'a' && c <= 'f')
        return (uint8_t)(c - 'a' + 10);
    return SPRITE_CLEAR;
}

void sprite_draw(Framebuffer *fb, int x, int y, const Sprite *s, int scale, bool flip_h,
                 bool flip_v, int quarter_turns)
{
    int turns = quarter_turns & 3;
    for (int sy = 0; sy < s->h; sy++)
        for (int sx = 0; sx < s->w; sx++) {
            uint8_t c = sprite_pixel(s, sx, sy);
            if (c == SPRITE_CLEAR)
                continue;
            int fx = flip_h ? s->w - 1 - sx : sx;
            int fy = flip_v ? s->h - 1 - sy : sy;
            int w = s->w, h = s->h;
            for (int t = 0; t < turns; t++) {   // clockwise: (x, y) -> (h - 1 - y, x)
                int nx = h - 1 - fy, ny = fx;
                fx = nx;
                fy = ny;
                int tmp = w;
                w = h;
                h = tmp;
            }
            fb_fill_rect(fb, (int16_t)(x + fx * scale), (int16_t)(y + fy * scale),
                         (uint16_t)scale, (uint16_t)scale, c);
        }
}

size_t sprite_fvb(const Sprite *s, uint8_t *out, size_t max)
{
    size_t size = FVB_HEADER_SIZE + fvb_raw_size(s->w, s->h);
    if (size > max)
        return 0;
    uint8_t pixels[16 * 16];
    for (int y = 0; y < s->h; y++)
        for (int x = 0; x < s->w; x++)
            pixels[y * s->w + x] = sprite_pixel(s, x, y);
    fvb_header h = { FVB_VERSION, s->w, s->h, SPRITE_CLEAR, FVB_RAW };
    fvb_write_header(&h, out);
    fvb_pack_raw(pixels, s->w, s->h, out + FVB_HEADER_SIZE);
    return size;
}

// Rows of A, B and C, leftmost pixel in bit 4.
static const uint8_t tiny_rows[3][7] = {
    { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },
    { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E },
    { 0x0F, 0x10, 0x10, 0x10, 0x10, 0x10, 0x0F },
};

static uint8_t tiny_glyphs[3 * 7];
static const FontRange tiny_range = { 'A', 3, 0 };
static const Font tiny_font = { 5, 7, 1, 1, 3, 0, &tiny_range, tiny_glyphs };

const Font *art_tiny_font(void)
{
    for (int g = 0; g < 3; g++)
        for (int r = 0; r < 7; r++)
            tiny_glyphs[g * 7 + r] = (uint8_t)(tiny_rows[g][r] << 3);
    return &tiny_font;
}

size_t art_tiny_fvf(uint8_t *out, size_t max)
{
    fvf_header h = { FVF_VERSION, FVF_UNCOMPRESSED, 5, 7, 3, 1, 'A' };
    size_t sheet = fvf_sheet_size(&h, 3);
    size_t size = FVF_HEADER_SIZE + FVF_RANGE_SIZE + sheet;
    if (size > max)
        return 0;
    fvf_write_header(&h, out);
    fvf_range range = { 'A', 3 };
    fvf_write_range(&range, out + FVF_HEADER_SIZE);
    uint8_t *p = out + FVF_HEADER_SIZE + FVF_RANGE_SIZE;
    memset(p, 0, sheet);
    size_t stride = fvf_sheet_stride(&h);
    // The three letters side by side, 15 pixels: bits 15..1 of a 16-bit row.
    for (int r = 0; r < 7; r++) {
        unsigned bits = (unsigned)(tiny_rows[0][r] << 10 | tiny_rows[1][r] << 5 | tiny_rows[2][r]);
        bits <<= 1;
        p[r * stride] = (uint8_t)(bits >> 8);
        p[r * stride + 1] = (uint8_t)bits;
    }
    return size;
}
