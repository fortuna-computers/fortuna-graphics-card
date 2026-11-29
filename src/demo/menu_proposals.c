// Temporary: landing-page proposals 2-5 (proposal 1, the starfield, is in
// page_menu.c). All 640x480, double buffer, redrawn every frame.
#include "gfx.h"
#include "menu_proposals.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static const char *const feature_line =
    "640x480 · 640x240 · 320x240  │  16 colors  │  keyboard & mouse  │  SPI";

static void bottom_hint(Framebuffer *fb, uint32_t frame, const char *hint)
{
    if (frame / 36 % 2 == 0)
        gfx_text_center(fb, fb->height - 16, gfx_fortuna(), C_SKY, hint);
}

static bool inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

// ---- 2: Sunset --------------------------------------------------------------------
// A striped sun on the horizon, a grid floor flowing towards you, the menu in
// a box on the floor.

enum { SUN_Y = 292, SUN_R = 118, BOX_X = 104, BOX_W = 432, BOX_Y = 318, ROW = 28 };

static void sunset_scenery(Framebuffer *fb, uint32_t frame)
{
    for (int i = 0; i < 60; i++) {
        int x = (i * 97 + 13) % 640, y = (i * 53 + 7) % 250;
        fb_set_pixel(fb, (int16_t)x, (int16_t)y, (i + (int)frame / 16) % 5 ? C_NAVY : C_SKY);
    }
    for (int dy = 1; dy <= SUN_R; dy++) {
        int gap = dy < 70 ? 6 - dy / 12 : 0;
        if (gap > 0 && (dy + (int)frame / 3) % 12 < gap)
            continue;
        uint8_t c = dy > 86 ? C_YELLOW : dy > 60 ? C_ORANGE : dy > 34 ? C_DARK_ORANGE
                  : dy > 14 ? C_RED : C_MAGENTA;
        int hw = (int)sqrtf((float)(SUN_R * SUN_R - dy * dy));
        fb_hline(fb, (int16_t)(320 - hw), (int16_t)(SUN_Y - dy), (int16_t)(2 * hw + 1), c);
    }
    float phase = (float)(frame % 30) / 30.0f;
    for (int k = 1; k < 24; k++) {
        float z = (float)k - phase;
        if (z < 1.0f)
            continue;
        int y = SUN_Y + (int)(170.0f / z);
        fb_hline(fb, 0, (int16_t)y, 640, z < 4 ? C_MAGENTA : z < 10 ? C_VIOLET : C_NAVY);
    }
    fb_hline(fb, 0, SUN_Y, 640, C_PINK);
    for (int k = -16; k <= 16; k++)
        fb_line(fb, (int16_t)(320 + k * 4), SUN_Y + 2, (int16_t)(320 + k * 120), 479, C_MAGENTA);
}

void menu_sunset_draw(Framebuffer *fb, uint32_t frame, int pointer_x, int pointer_y,
                      const DemoSection *sections, int count, int selected)
{
    (void)pointer_x, (void)pointer_y;
    fb_clear(fb, C_BLACK);
    sunset_scenery(fb, frame);
    menu_logo(fb, frame, 320, 28, 6, 5, 10, true);
    gfx_text_center(fb, 122, gfx_ibm(), C_WHITE,
                    "A 16-color graphics card on the Raspberry Pi Pico 2");
    gfx_text_center(fb, 142, gfx_fortuna(), C_SKY, feature_line);

    int h = count * ROW + 12;
    fb_fill_rect(fb, BOX_X, BOX_Y, BOX_W, (uint16_t)h, C_BLACK);
    fb_rect(fb, BOX_X, BOX_Y, BOX_W, (uint16_t)h, C_PINK);
    for (int i = 0; i < count; i++) {
        int y = BOX_Y + 8 + i * ROW;
        bool on = i == selected;
        if (on)
            fb_fill_rect(fb, BOX_X + 2, (int16_t)(y - 3), BOX_W - 4, ROW - 4, C_NAVY);
        char key[12];
        snprintf(key, sizeof key, "%d", i + 1);
        gfx_text(fb, BOX_X + 14, y, gfx_vga(), on ? C_YELLOW : C_PINK, key);
        gfx_text(fb, BOX_X + 40, y, gfx_vga(), on ? C_YELLOW : C_WHITE, sections[i].name);
        gfx_text(fb, BOX_X + 236, y + 1, gfx_fortuna(), C_SKY, sections[i].blurb);
    }
    bottom_hint(fb, frame, "↑ ↓ and Enter, a number, or a click");
}

int menu_sunset_item_at(int x, int y, int count)
{
    for (int i = 0; i < count; i++)
        if (inside(x, y, BOX_X, BOX_Y + 5 + i * ROW, BOX_W, ROW))
            return i;
    return -1;
}

// ---- 3: Tiles -------------------------------------------------------------------
// A small logo and four big tiles, each with a live preview of its section.

enum { TILE_W = 288, TILE_H = 166 };
static const int tile_x[] = { 24, 328, 24, 328 };
static const int tile_y[] = { 110, 110, 288, 288 };

static void preview_balls(Framebuffer *fb, int x, int y, uint32_t frame)
{
    fb_hline(fb, (int16_t)x, (int16_t)(y + 80), 200, C_BLUE);
    for (int i = 0; i < 3; i++) {
        int t = ((int)frame * 2 + i * 40) % 128;
        int h = abs(64 - t);   // up and down
        int bx = x + 30 + i * 70, by = y + 70 - (64 * 64 - h * h) / 64;
        static const uint8_t c[3][2] = { { C_RED, C_PINK }, { C_BLUE, C_CYAN },
                                         { C_GREEN, C_LIME } };
        gfx_disc(fb, bx, y + 79, 8 - (64 - h) / 16, 2, C_NAVY);
        gfx_disc(fb, bx, by, 10, 10, c[i][0]);
        gfx_disc(fb, bx - 3, by - 3, 3, 3, c[i][1]);
    }
}

static void preview_colors(Framebuffer *fb, int x, int y, uint32_t frame)
{
    for (int i = 0; i < 16; i++)
        fb_fill_rect(fb, (int16_t)(x + i * 12), (int16_t)y, 11, 44,
                     (uint8_t)((i + (int)frame / 8) % 16));
    static const uint8_t bayer[4][4] = {
        { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 },
    };
    static const uint8_t ramp[] = { C_BLACK, C_RED, C_ORANGE, C_YELLOW, C_WHITE };
    for (int px = 0; px < 192; px++) {
        int pos = px * 4 * 16 / 192, seg = pos / 16, frac = pos % 16;
        for (int py = 0; py < 30; py++)
            fb_set_pixel(fb, (int16_t)(x + px), (int16_t)(y + 52 + py),
                         frac > bayer[py % 4][px % 4] ? ramp[seg + 1] : ramp[seg]);
    }
}

static void preview_cube(Framebuffer *fb, int x, int y, uint32_t frame)
{
    float a = (float)frame * 0.03f, b = (float)frame * 0.017f;
    int16_t px[8], py[8];
    for (int i = 0; i < 8; i++) {
        float vx = i & 1 ? 1 : -1, vy = i & 2 ? 1 : -1, vz = i & 4 ? 1 : -1;
        float x1 = vx * cosf(a) + vz * sinf(a), z1 = -vx * sinf(a) + vz * cosf(a);
        float y2 = vy * cosf(b) - z1 * sinf(b), z2 = vy * sinf(b) + z1 * cosf(b);
        float p = 4.0f / (4.0f + z2);
        px[i] = (int16_t)(x + 96 + x1 * 30 * p);
        py[i] = (int16_t)(y + 42 + y2 * 30 * p);
    }
    for (int i = 0; i < 8; i++)
        for (int k = 0; k < 3; k++) {
            int j = i ^ (1 << k);
            if (j > i)
                fb_line(fb, px[i], py[i], px[j], py[j], C_CYAN);
        }
    fb_hline(fb, (int16_t)x, (int16_t)(y + 86), 192, C_MAGENTA);
}

static void preview_api(Framebuffer *fb, int x, int y, uint32_t frame)
{
    const Font *small = gfx_fortuna();
    gfx_text(fb, x, y, small, C_WHITE, "fc_line(buf, max,");
    gfx_text(fb, x, y + 14, small, C_WHITE, "  24, 104, 264, 24, 14);");
    static const uint8_t bytes[] = { 0x24, 0x18, 0x00, 0x68, 0x00, 0x08, 0x01 };
    static const uint8_t colors[] = { C_RED, C_BLUE, C_BLUE, C_GREEN, C_GREEN, C_VIOLET,
                                      C_VIOLET };
    int shown = (int)(frame / 10 % 10);
    for (int i = 0; i < 7 && i < shown; i++) {
        char hex[4];
        snprintf(hex, sizeof hex, "%02X", bytes[i]);
        fb_fill_rect(fb, (int16_t)(x + i * 26), (int16_t)(y + 36), 24, 16, colors[i]);
        gfx_text(fb, x + i * 26 + 5, y + 37, small, C_WHITE, hex);
    }
    fb_line(fb, (int16_t)x, (int16_t)(y + 86), (int16_t)(x + 190), (int16_t)(y + 60), C_YELLOW);
}

typedef void (*Preview)(Framebuffer *fb, int x, int y, uint32_t frame);
static const Preview previews[] = { preview_balls, preview_colors, preview_cube, preview_api };

void menu_tiles_draw(Framebuffer *fb, uint32_t frame, int pointer_x, int pointer_y,
                     const DemoSection *sections, int count, int selected)
{
    (void)pointer_x, (void)pointer_y;
    fb_clear(fb, C_BLACK);
    menu_logo(fb, frame, 320, 8, 4, 4, 6, true);
    gfx_text_center(fb, 84, gfx_fortuna(), C_SKY, feature_line);
    for (int i = 0; i < count && i < 4; i++) {
        int x = tile_x[i], y = tile_y[i];
        bool on = i == selected;
        fb_rect(fb, (int16_t)x, (int16_t)y, TILE_W, TILE_H, on ? C_YELLOW : C_BLUE);
        if (on)
            fb_rect(fb, (int16_t)(x + 1), (int16_t)(y + 1), TILE_W - 2, TILE_H - 2, C_YELLOW);
        char title[48];
        snprintf(title, sizeof title, "%d %s", i + 1, sections[i].name);
        gfx_text(fb, x + 10, y + 8, gfx_vga(), on ? C_YELLOW : C_WHITE, title);
        gfx_text(fb, x + 10, y + 26, gfx_fortuna(), C_SKY, sections[i].blurb);
        previews[i](fb, x + 48, y + 54, frame);
    }
    bottom_hint(fb, frame, "arrows and Enter, a number, or a click");
}

int menu_tiles_item_at(int x, int y, int count)
{
    for (int i = 0; i < count && i < 4; i++)
        if (inside(x, y, tile_x[i], tile_y[i], TILE_W, TILE_H))
            return i;
    return -1;
}

// ---- 4: Copper ------------------------------------------------------------------
// Copper bars swinging behind a white logo, the menu, and a sine scroller
// telling what the card does.

enum { LIST_Y = 236, LIST_ROW = 30 };

static const char scroller[] =
    "Welcome to FORTUNA, a 16-color graphics card on the Raspberry Pi Pico 2  *  three "
    "resolutions, one or two buffers  *  lines, circles, polygons, text, images  *  a USB "
    "keyboard and mouse  *  driven over SPI by any host  *  pick a section above!        ";

void menu_copper_draw(Framebuffer *fb, uint32_t frame, int pointer_x, int pointer_y,
                      const DemoSection *sections, int count, int selected)
{
    (void)pointer_x, (void)pointer_y;
    fb_clear(fb, C_BLACK);
    static const uint8_t ramps[3][8] = {
        { C_WHITE, C_YELLOW, C_ORANGE, C_DARK_ORANGE, C_RED, C_RED, C_MAGENTA, C_NAVY },
        { C_WHITE, C_CYAN, C_SKY, C_SKY, C_BLUE, C_BLUE, C_NAVY, C_NAVY },
        { C_WHITE, C_PINK, C_VIOLET, C_VIOLET, C_MAGENTA, C_MAGENTA, C_NAVY, C_NAVY },
    };
    const int f = (int)frame;
    for (int i = 0; i < 3; i++) {
        int cy = 100 + gfx_sin(f * 2 + i * 85) * 70 / 127;
        for (int d = -14; d <= 14; d++)
            fb_hline(fb, 0, (int16_t)(cy + d), 640, ramps[i][abs(d) / 2]);
    }
    menu_logo(fb, frame, 320, 52, 6, 6, 0, false);
    gfx_text_center(fb, 196, gfx_ibm(), C_WHITE,
                    "A 16-color graphics card on the Raspberry Pi Pico 2");
    for (int i = 0; i < count; i++) {
        int y = LIST_Y + i * LIST_ROW;
        bool on = i == selected;
        char line[64];
        snprintf(line, sizeof line, "%s %d  %s", on ? "►" : " ", i + 1, sections[i].name);
        gfx_text(fb, 150, y, gfx_vga(), on ? C_YELLOW : C_WHITE, line);
        gfx_text(fb, 400, y + 1, gfx_fortuna(), C_SKY, sections[i].blurb);
    }
    // The scroller: 2x2 VGA, every column on its own wave.
    const Font *font = gfx_vga();
    const int adv = 16, len = (int)sizeof scroller - 1;
    int scroll = (f * 3) % (640 + len * adv);
    for (int i = 0; i < len; i++) {
        int bx = 640 + i * adv - scroll;
        if (bx < -adv || bx >= 640)
            continue;
        const uint8_t *g = font_glyph(font, (uint8_t)scroller[i]);
        for (int col = 0; col < 8; col++) {
            int x = bx + col * 2;
            int y0 = 392 + gfx_sin(x + f * 3) * 20 / 127;
            uint8_t c = gfx_rainbow((x + 640) / 16 + f / 3);
            for (int r = 0; r < 16; r++)
                if (g[r] & (0x80 >> col))
                    fb_fill_rect(fb, (int16_t)x, (int16_t)(y0 + r * 2), 2, 2, c);
        }
    }
}

int menu_copper_item_at(int x, int y, int count)
{
    for (int i = 0; i < count; i++)
        if (inside(x, y, 140, LIST_Y - 4 + i * LIST_ROW, 500, LIST_ROW))
            return i;
    return -1;
}

// ---- 5: Spec sheet ----------------------------------------------------------------
// A spinning wireframe on the left, what the card does on the right, the
// sections as a row of buttons.

enum { BTN_Y = 386, BTN_W = 146, BTN_H = 52, BTN_STEP = 154 };

void menu_spec_draw(Framebuffer *fb, uint32_t frame, int pointer_x, int pointer_y,
                    const DemoSection *sections, int count, int selected)
{
    (void)pointer_x, (void)pointer_y;
    fb_clear(fb, C_BLACK);
    menu_logo(fb, frame, 160, 24, 3, 3, 4, true);
    // An octahedron inside a cube, spinning.
    float a = (float)frame * 0.02f, b = (float)frame * 0.011f;
    static const float verts[14][3] = {
        { -1, -1, -1 }, { 1, -1, -1 }, { -1, 1, -1 }, { 1, 1, -1 },
        { -1, -1, 1 },  { 1, -1, 1 },  { -1, 1, 1 },  { 1, 1, 1 },
        { 0, 0, -1.4f }, { 0, 0, 1.4f }, { 0, -1.4f, 0 }, { 0, 1.4f, 0 },
        { -1.4f, 0, 0 }, { 1.4f, 0, 0 },
    };
    int16_t px[14], py[14];
    for (int i = 0; i < 14; i++) {
        float x = verts[i][0], y = verts[i][1], z = verts[i][2];
        float x1 = x * cosf(a) + z * sinf(a), z1 = -x * sinf(a) + z * cosf(a);
        float y2 = y * cosf(b) - z1 * sinf(b), z2 = y * sinf(b) + z1 * cosf(b);
        float p = 5.0f / (5.0f + z2);
        px[i] = (int16_t)(160 + x1 * 80 * p);
        py[i] = (int16_t)(220 + y2 * 80 * p);
    }
    for (int i = 0; i < 8; i++)
        for (int k = 0; k < 3; k++) {
            int j = i ^ (1 << k);
            if (j > i)
                fb_line(fb, px[i], py[i], px[j], py[j], C_BLUE);
        }
    for (int i = 8; i < 14; i++)
        for (int j = i + 1; j < 14; j++)
            if ((i ^ j) > 1 || i / 2 != j / 2)
                fb_line(fb, px[i], py[i], px[j], py[j], C_CYAN);

    gfx_text(fb, 330, 30, gfx_vga(), C_YELLOW, "What the card does");
    fb_hline(fb, 330, 48, 290, C_BLUE);
    static const struct {
        uint8_t color;
        const char *text;
    } specs[] = {
        { C_RED, "640x480, 640x240 and 320x240" },
        { C_ORANGE, "16 colors, one or two buffers" },
        { C_YELLOW, "pixels, lines, circles, polygons" },
        { C_LIME, "text in 4 fonts, 8 more uploaded" },
        { C_CYAN, "images: upload, flip, turn, cut" },
        { C_SKY, "scrolling, FPS overlay" },
        { C_VIOLET, "USB keyboard and mouse" },
        { C_PINK, "commands over SPI from any host" },
        { C_WHITE, "on a Raspberry Pi Pico 2" },
    };
    for (int i = 0; i < 9; i++) {
        int y = 62 + i * 30;
        fb_fill_rect(fb, 332, (int16_t)(y + 3), 10, 10, specs[i].color);
        gfx_text(fb, 352, y, gfx_ibm(), C_WHITE, specs[i].text);
    }
    for (int i = 0; i < count && i < 4; i++) {
        int x = 16 + i * BTN_STEP;
        bool on = i == selected;
        fb_fill_rect(fb, (int16_t)x, BTN_Y, BTN_W, BTN_H, on ? C_YELLOW : C_NAVY);
        char num[12];
        snprintf(num, sizeof num, "%d", i + 1);
        uint8_t fg = on ? C_BLACK : C_WHITE;
        gfx_text(fb, x + 8, BTN_Y + 6, gfx_vga(), fg, num);
        gfx_text(fb, x + 8, BTN_Y + 28, gfx_fortuna(), fg, sections[i].name);
    }
    bottom_hint(fb, frame, "← → and Enter, a number, or a click");
}

int menu_spec_item_at(int x, int y, int count)
{
    for (int i = 0; i < count && i < 4; i++)
        if (inside(x, y, 16 + i * BTN_STEP, BTN_Y, BTN_W, BTN_H))
            return i;
    return -1;
}
