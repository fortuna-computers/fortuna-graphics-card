#include "fps.h"

#include "fonts/builtin.h"

// See pointer.c: on the Pico the overlay runs in the video interrupt.
#if FORTUNA_PICO
#define TIME_CRITICAL [[gnu::section(".time_critical.fb_fps")]]
#else
#define TIME_CRITICAL
#endif

enum { BLACK = 0x0, WHITE = 0xF, MAX_SHOWN = 999, GLYPH_WIDTH = 7 };

// The characters the overlay uses (indices below), copied from the built-in
// 7x14 font into RAM when it is turned on, so the video interrupt never
// reads flash.
static const char charset[] = "0123456789 FPS";
enum { CHARSET_SIZE = sizeof charset - 1 };
static uint8_t glyph_rows[CHARSET_SIZE][FB_FPS_TEXT_HEIGHT];
static atomic_bool glyphs_ready;   // set by Core 0, read by the output

static void copy_glyphs(void)
{
    const Font *f = &font_fortuna;   // 7 wide: one byte per row
    for (int i = 0; i < CHARSET_SIZE; i++) {
        const uint8_t *glyph = font_glyph(f, (uint8_t)charset[i]);
        for (int v = 0; v < FB_FPS_TEXT_HEIGHT && v < f->height; v++)
            glyph_rows[i][v] = glyph[v * f->row_bytes];
    }
    atomic_store_explicit(&glyphs_ready, true, memory_order_release);
}

// Renders "NNN FPS" into fps.text, so the overlay only copies bits. On the
// Pico this runs in the video interrupt: RAM only, no snprintf.
enum { SPACE = 10, LETTER_F = 11, LETTER_P = 12, LETTER_S = 13 };

TIME_CRITICAL
static void render(FbFps *fps)
{
    unsigned n = fps->value > MAX_SHOWN ? MAX_SHOWN : fps->value;
    uint8_t text[FB_FPS_CHARS] = { SPACE, SPACE, SPACE, SPACE, LETTER_F, LETTER_P, LETTER_S };
    for (int i = 2; i >= 0 && (n > 0 || i == 2); i--, n /= 10)
        text[i] = (uint8_t)(n % 10);
    for (int v = 0; v < FB_FPS_TEXT_HEIGHT; v++) {
        uint64_t bits = 0;
        for (int i = 0; i < FB_FPS_CHARS; i++)
            bits |= (uint64_t)glyph_rows[text[i]][v] << (56 - i * GLYPH_WIDTH);
        fps->text[v] = bits;
    }
}

// Rendering here races with the output's own update at worst for one frame
// of the text, which the next update repaints.
void fb_fps_show(Framebuffer *fb, bool on)
{
    if (on) {
        if (!atomic_load_explicit(&glyphs_ready, memory_order_acquire))
            copy_glyphs();
        render(&fb->fps);
    }
    atomic_store_explicit(&fb->fps.on, on, memory_order_relaxed);
}

TIME_CRITICAL
void fb_fps_vsync(Framebuffer *fb)
{
    FbFps *fps = &fb->fps;
    if (++fps->vsyncs < FB_FPS_PERIOD)
        return;
    fps->value = fps->swaps;
    fps->swaps = 0;
    fps->vsyncs = 0;
    if (atomic_load_explicit(&glyphs_ready, memory_order_acquire))
        render(fps);
}

TIME_CRITICAL
void fb_fps_overlay_row(const Framebuffer *fb, int row, uint8_t *row_copy)
{
    if (!fb_fps_on_row(fb, row))
        return;
    int left = fb->width - FB_FPS_WIDTH;
    int v = row - FB_FPS_MARGIN;
    uint64_t bits = v >= 0 && v < FB_FPS_TEXT_HEIGHT ? fb->fps.text[v] : 0;
    for (int i = 0; i < FB_FPS_WIDTH; i++) {
        int x = left + i;
        if (x < 0)
            continue;
        int u = i - FB_FPS_MARGIN;
        bool ink = u >= 0 && u < 64 && (bits >> (63 - u) & 1);
        uint8_t color = ink ? WHITE : BLACK;
        uint8_t *byte = &row_copy[x / 2];
        *byte = x % 2 == 0 ? (uint8_t)((*byte & 0x0F) | color << 4)
                           : (uint8_t)((*byte & 0xF0) | color);
    }
}
