// Animations 3: copper bars, parallax stars and a sine scroller in 640x480,
// double buffered and redrawn every frame. The wheel changes the scroller's
// speed.
#include "gfx.h"
#include "pages.h"

#include <stdlib.h>

enum {
    N_STARS = 120,
    BAR_HALF = 14,          // a bar is 2 * BAR_HALF + 1 rows
    BARS_Y = 120,           // centre of the bars' swing
    SCROLL_Y = 330,         // baseline of the scroller's wave
    SCROLL_SX = 3,          // the VGA font at 3x3
    SCROLL_SY = 3,
};

static const char scroll_text[] =
    "FORTUNA GRAPHICS CARD  ☼  16 colors on a Raspberry Pi Pico 2  ☼  "
    "640x480, 640x240 and 320x240, with one buffer or two  ☼  "
    "lines, circles, polygons, text in four fonts, images  ☼  "
    "a USB keyboard and mouse  ☼  driven over SPI by any host, or as a VT220 terminal  "
    "☼  everything on this screen is drawn by the card itself  ☼  "
    "thanks for watching!        ";

// Bar color by distance from its middle row (0..BAR_HALF / 2).
static const uint8_t ramps[4][8] = {
    { C_WHITE, C_YELLOW, C_ORANGE, C_DARK_ORANGE, C_RED, C_RED, C_MAGENTA, C_NAVY },
    { C_WHITE, C_CYAN, C_SKY, C_SKY, C_BLUE, C_BLUE, C_NAVY, C_NAVY },
    { C_WHITE, C_YELLOW, C_LIME, C_LIME, C_GREEN, C_GREEN, C_DARK_GREEN, C_DARK_GREEN },
    { C_WHITE, C_PINK, C_VIOLET, C_VIOLET, C_MAGENTA, C_MAGENTA, C_NAVY, C_NAVY },
};

static struct {
    float x[N_STARS];
    int16_t y[N_STARS];
    int scroll;     // pixels the text has moved
    int speed;
    uint32_t text[sizeof scroll_text];   // the text as code points
    int length;
} copper;

static void reset(void)
{
    for (int i = 0; i < N_STARS; i++) {
        copper.x[i] = gfx_random_f(0, 640);
        copper.y[i] = (int16_t)gfx_random(0, 480 - DEMO_FOOTER_HEIGHT - 1);
    }
    copper.scroll = 0;
    copper.speed = 4;
    if (copper.length == 0)
        copper.length = gfx_decode_utf8(scroll_text, copper.text, (int)sizeof scroll_text);
}

static void draw_stars(Framebuffer *fb)
{
    for (int i = 0; i < N_STARS; i++) {
        int layer = i % 3;
        copper.x[i] -= 1.0f + (float)layer * 1.5f;
        if (copper.x[i] < 0)
            copper.x[i] += 640;
        uint8_t c = layer == 0 ? C_NAVY : layer == 1 ? C_SKY : C_WHITE;
        fb_hline(fb, (int16_t)copper.x[i], copper.y[i], (int16_t)(layer + 1), c);
    }
}

// The bars swing on a circle seen edge on: the ones behind are drawn first.
static void draw_bars(Framebuffer *fb, int f)
{
    int order[4] = { 0, 1, 2, 3 }, depth[4];
    for (int i = 0; i < 4; i++)
        depth[i] = gfx_cos(f * 2 + i * 64);
    for (int i = 0; i < 4; i++)
        for (int j = i + 1; j < 4; j++)
            if (depth[order[j]] > depth[order[i]]) {
                int t = order[i];
                order[i] = order[j];
                order[j] = t;
            }
    for (int k = 0; k < 4; k++) {
        int i = order[k];
        int cy = BARS_Y + gfx_sin(f * 2 + i * 64) * 80 / 127;
        for (int d = -BAR_HALF; d <= BAR_HALF; d++)
            fb_hline(fb, 0, (int16_t)(cy + d), 640, ramps[i][abs(d) / 2]);
    }
}

// Every font column of every character on its own point of the wave.
static void draw_scroller(Framebuffer *fb, int f)
{
    const Font *font = gfx_vga();
    const int adv = font->width * SCROLL_SX;
    const int span = 640 + copper.length * adv;
    int scroll = copper.scroll % span;
    for (int i = 0; i < copper.length; i++) {
        int bx = 640 + i * adv - scroll;
        if (bx < -adv || bx >= 640)
            continue;
        const uint8_t *g = font_glyph(font, copper.text[i]);
        for (int col = 0; col < font->width; col++) {
            int x = bx + col * SCROLL_SX;
            int y0 = SCROLL_Y + gfx_sin(x / 2 + f * 3) * 48 / 127;
            uint8_t c = gfx_rainbow((x + 640) / 24 + f / 3);
            for (int r = 0; r < font->height; r++) {
                if (!(g[r * font->row_bytes + col / 8] & (0x80 >> (col % 8))))
                    continue;
                int y = y0 + r * SCROLL_SY;
                fb_fill_rect(fb, (int16_t)(x + 3), (int16_t)(y + 3), SCROLL_SX, SCROLL_SY, C_NAVY);
                fb_fill_rect(fb, (int16_t)x, (int16_t)y, SCROLL_SX, SCROLL_SY, c);
            }
        }
    }
}

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)full;
    if (frame == 0)
        reset();
    const int f = (int)frame;
    fb_clear(fb, C_BLACK);
    draw_stars(fb);
    draw_bars(fb, f);
    const Font *vga = gfx_vga();
    gfx_text_center(fb, 236, vga, C_WHITE, "« FORTUNA »");
    draw_scroller(fb, f);
    copper.scroll += copper.speed;
    gfx_text_bg(fb, 4, 4, gfx_fortuna(), C_YELLOW, C_BLACK,
                " COPPER BARS │ 640x480, double buffer │ wheel: speed ");
}

static void input(const InputEvent *ev)
{
    if (ev->type != INPUT_MOUSE_BUTTON || !ev->pressed)
        return;
    if (ev->button == INPUT_BUTTON_WHEEL_UP && copper.speed < 12)
        copper.speed++;
    else if (ev->button == INPUT_BUTTON_WHEEL_DOWN && copper.speed > 0)
        copper.speed--;
}

const DemoPage page_copper = { "Copper bars", FB_RES_640X480, true, draw, input };
