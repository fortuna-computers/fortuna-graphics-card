#include "gfx.h"

#include "fonts/builtin.h"
#include "fonts/utf8.h"
#include "images/fvb.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

const Font *gfx_fortuna(void)
{
    return &font_fortuna;
}

const Font *gfx_ibm(void)
{
    return &font_ibm;
}

const Font *gfx_vga(void)
{
    return &font_vga;
}

static const uint8_t rainbow[] = {
    C_RED, C_DARK_ORANGE, C_ORANGE, C_YELLOW, C_LIME, C_GREEN,
    C_CYAN, C_SKY, C_VIOLET, C_MAGENTA, C_PINK,
};

uint8_t gfx_rainbow(int i)
{
    int n = (int)sizeof rainbow;
    return rainbow[((i % n) + n) % n];
}

int gfx_text(Framebuffer *fb, int x, int y, const Font *f, uint8_t fg, const char *text)
{
    return font_draw_text(fb, (int16_t)x, (int16_t)y, f, fg, FONT_TRANSPARENT, text, strlen(text));
}

int gfx_text_bg(Framebuffer *fb, int x, int y, const Font *f, uint8_t fg, uint8_t bg,
                const char *text)
{
    return font_draw_text(fb, (int16_t)x, (int16_t)y, f, fg, bg, text, strlen(text));
}

int gfx_text_width(const Font *f, const char *text)
{
    Utf8Decoder d = { 0 };
    uint32_t out[2];
    int n = 0;
    for (const char *p = text; *p != '\0'; p++)
        n += utf8_feed(&d, (uint8_t)*p, out);
    if (utf8_finish(&d, out))
        n++;
    return n * f->width;
}

int gfx_decode_utf8(const char *text, uint32_t *out, int max)
{
    Utf8Decoder d = { 0 };
    uint32_t cp[2];
    int n = 0;
    for (const char *p = text; *p != '\0'; p++) {
        int got = utf8_feed(&d, (uint8_t)*p, cp);
        for (int i = 0; i < got && n < max; i++)
            out[n++] = cp[i];
    }
    if (utf8_finish(&d, cp) && n < max)
        out[n++] = cp[0];
    return n;
}

void gfx_text_center(Framebuffer *fb, int y, const Font *f, uint8_t fg, const char *text)
{
    gfx_text(fb, (fb->width - gfx_text_width(f, text)) / 2, y, f, fg, text);
}

void gfx_big_char(Framebuffer *fb, int x, int y, const Font *f, uint32_t ch, int sx, int sy,
                  uint8_t color, int phase)
{
    const uint8_t *g = font_glyph(f, ch);
    for (int r = 0; r < f->height; r++) {
        uint8_t c = phase >= 0 ? gfx_rainbow(phase + r) : color;
        for (int col = 0; col < f->width; col++)
            if (g[r * f->row_bytes + col / 8] & (0x80 >> (col % 8)))
                fb_fill_rect(fb, (int16_t)(x + col * sx), (int16_t)(y + r * sy), (uint16_t)sx,
                             (uint16_t)sy, c);
    }
}

void gfx_big_text(Framebuffer *fb, int x, int y, const Font *f, const char *text, int sx, int sy,
                  uint8_t color)
{
    for (; *text != '\0'; text++, x += f->width * sx)
        gfx_big_char(fb, x, y, f, (uint8_t)*text, sx, sy, color, -1);
}

int gfx_sin(int a)
{
    static int8_t table[256];
    static bool built;
    if (!built) {
        for (int i = 0; i < 256; i++)
            table[i] = (int8_t)lroundf(127.0f * sinf((float)i * 6.28318531f / 256.0f));
        built = true;
    }
    return table[a & 255];
}

enum { RANDOM_SEED = 0x2545F491 };
static uint32_t random_state = RANDOM_SEED;

int gfx_random(int lo, int hi)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return lo + (int)(random_state % (uint32_t)(hi - lo + 1));
}

void gfx_random_restart(void)
{
    random_state = RANDOM_SEED;
}

int gfx_hex_lines(const uint8_t *bytes, int len, int per_line, char lines[][64], int max_lines)
{
    int used = 0;
    for (int i = 0; i < len && used < max_lines; i += per_line, used++) {
        char *p = lines[used];
        p[0] = '\0';
        for (int k = i; k < len && k < i + per_line; k++)
            p += sprintf(p, k == i ? "%02X" : " %02X", bytes[k]);
    }
    return used;
}

float gfx_random_f(float lo, float hi)
{
    return lo + (hi - lo) * (float)gfx_random(0, 65535) / 65535.0f;
}

void gfx_disc(Framebuffer *fb, int cx, int cy, int rx, int ry, uint8_t color)
{
    if (rx <= 0 || ry <= 0) {
        fb_set_pixel(fb, (int16_t)cx, (int16_t)cy, color);
        return;
    }
    for (int dy = -ry; dy <= ry; dy++) {
        float t = 1.0f - (float)(dy * dy) / (float)(ry * ry);
        int hw = (int)((float)rx * sqrtf(t > 0 ? t : 0) + 0.5f);
        fb_hline(fb, (int16_t)(cx - hw), (int16_t)(cy + dy), (int16_t)(2 * hw + 1), color);
    }
}

bool gfx_draw_fvb(Framebuffer *fb, int x, int y, const uint8_t *fvb, size_t size)
{
    fvb_header h;
    if (size < FVB_HEADER_SIZE || !fvb_parse_header(fvb, &h)) {
        fprintf(stderr, "demo: bad FVB picture (%zu bytes)\n", size);
        return false;
    }
    const uint8_t *data = fvb + FVB_HEADER_SIZE;
    size_t left = size - FVB_HEADER_SIZE;
    if (h.format == FVB_RAW) {
        size_t row = ((size_t)h.width + 1) / 2;
        if (left < row * h.height) {
            fprintf(stderr, "demo: FVB picture too short\n");
            return false;
        }
        for (int r = 0; r < h.height; r++)
            fb_draw_packed(fb, (int16_t)x, (int16_t)(y + r), data + row * (size_t)r, 0, h.width,
                           FVB_NO_TRANSPARENCY);
        return true;
    }
    // RLE: one byte per run, high nibble = length - 1, low nibble = color.
    int px = 0, py = 0;
    for (size_t i = 0; i < left && py < h.height; i++) {
        int len = (data[i] >> 4) + 1;
        fb_hline(fb, (int16_t)(x + px), (int16_t)(y + py), (int16_t)len, data[i] & 0x0F);
        px += len;
        if (px >= h.width) {
            px = 0;
            py++;
        }
    }
    return true;
}

void gfx_page_title(Framebuffer *fb, const char *title, const char *line1, const char *line2)
{
    int x = 16;
    gfx_big_text(fb, x + 2, 8, gfx_vga(), title, 2, 2, C_NAVY);
    gfx_big_text(fb, x, 6, gfx_vga(), title, 2, 2, C_YELLOW);
    x += (int)strlen(title) * 16 + 16;
    const Font *small = gfx_fortuna();
    if (line1 != nullptr)
        gfx_text(fb, x, 8, small, C_SKY, line1);
    if (line2 != nullptr)
        gfx_text(fb, x, 22, small, C_BLUE, line2);
}

void *gfx_scratch(size_t size)
{
    alignas(max_align_t) static uint8_t scratch[GFX_SCRATCH_SIZE];
    if (size > sizeof scratch) {
        fprintf(stderr, "demo: page needs %zu bytes of scratch, has %zu\n", size, sizeof scratch);
        return nullptr;
    }
    return scratch;
}
