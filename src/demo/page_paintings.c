// Color 3 and 4: two paintings in 16 colors, dithered on the PC by
// fvb-convert (art/paintings.c), and the same detail dithered three ways.
// 640x480, one buffer, drawn once.
#include "art/paintings.h"
#include "gfx.h"
#include "pages.h"

static void caption(Framebuffer *fb, int x, int y, const char *title, const char *detail)
{
    const Font *small = gfx_fortuna();
    gfx_text(fb, x, y, gfx_ibm(), C_WHITE, title);
    gfx_text(fb, x, y + 17, small, C_SKY, detail);
}

static void draw_wave(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    if (!full)
        return;
    fb_clear(fb, C_BLACK);
    gfx_draw_fvb(fb, 0, 0, art_great_wave, art_great_wave_size);
    caption(fb, 8, 432, "The Great Wave off Kanagawa · Katsushika Hokusai, c. 1831",
            "640x430, Floyd-Steinberg dithering by fvb-convert");
}

// Zooms a w x h region of the screen at (sx, sy) by 2 into (dx, dy).
static void zoom2(Framebuffer *fb, int sx, int sy, int w, int h, int dx, int dy)
{
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            fb_fill_rect(fb, (int16_t)(dx + 2 * x), (int16_t)(dy + 2 * y), 2, 2,
                         fb_get_pixel(fb, (int16_t)(sx + x), (int16_t)(sy + y)));
}

static void draw_gothic(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    if (!full)
        return;
    fb_clear(fb, C_BLACK);
    gfx_page_title(fb, "AMERICAN GOTHIC", "Grant Wood, 1930", "320x386, Floyd-Steinberg");
    gfx_draw_fvb(fb, 16, 46, art_american_gothic, art_american_gothic_size);

    const Font *small = gfx_fortuna();
    const int x0 = 356, y0 = 70, step = 90;
    gfx_text(fb, x0, 48, gfx_ibm(), C_YELLOW, "Dithering, three ways");
    static const struct {
        const uint8_t *fvb;
        const size_t *size;
        const char *name;
    } faces[] = {
        { art_gothic_face_none, &art_gothic_face_none_size, "nearest" },
        { art_gothic_face_ordered, &art_gothic_face_ordered_size, "Bayer 4x4" },
        { art_gothic_face_fs, &art_gothic_face_fs_size, "Floyd-St." },
    };
    for (int i = 0; i < 3; i++) {
        int x = x0 + i * step;
        gfx_draw_fvb(fb, x, y0, faces[i].fvb, *faces[i].size);
        gfx_text(fb, x, y0 + 102, small, C_WHITE, faces[i].name);
        // His left eye, twice as big.
        zoom2(fb, x + 42, y0 + 28, 42, 40, x, y0 + 122);
    }
    // The zoomed region, framed on each picture.
    for (int i = 0; i < 3; i++) {
        int x = x0 + i * step + 42;
        fb_rect(fb, (int16_t)(x - 1), (int16_t)(y0 + 27), 44, 42, C_BLACK);
        fb_rect(fb, (int16_t)(x - 2), (int16_t)(y0 + 26), 46, 44, C_WHITE);
    }
    gfx_text(fb, x0, y0 + 206, small, C_BLUE, "the framed part, zoomed 2x");

    static const char *const notes[] = {
        "nearest: every pixel takes the closest",
        "of the 16 colors; flat, with bands.",
        "Bayer: a fixed 4x4 threshold pattern;",
        "steady when the picture moves.",
        "Floyd-Steinberg: each pixel's error",
        "spreads to its neighbors; the finest.",
        "",
        "All three made on the PC by fvb-convert;",
        "the card only stores and draws them.",
    };
    for (int i = 0; i < (int)(sizeof notes / sizeof notes[0]); i++)
        gfx_text(fb, x0, 304 + i * 15, small, i < 6 && i % 2 == 0 ? C_CYAN : C_SKY, notes[i]);
}

const DemoPage page_great_wave = { "The Great Wave", FB_RES_640X480, false, draw_wave, nullptr };
const DemoPage page_american_gothic = { "American Gothic", FB_RES_640X480, false, draw_gothic,
                                        nullptr };
