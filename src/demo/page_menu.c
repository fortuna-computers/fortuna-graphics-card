// The landing page, after fortuna-vga's intro: a starfield flying out of a
// point that follows the mouse, a wavy rainbow logo, what the card does, and
// the menu of sections. 640x480, double buffer, redrawn every frame.
#include "gfx.h"
#include "pages.h"

#include <stdio.h>

enum {
    N_STARS = 180,
    LOGO_SX = 5,
    LOGO_SY = 5,
    MENU_Y = 260,
    MENU_STEP = 24,
    MENU_X = 150,          // clickable from here to the right edge
    KEY_X = 160,
    NAME_X = 196,
    BLURB_X = 400,
};

static const char logo[] = "FORTUNA";

static struct {
    float x, y, z;
} stars[N_STARS];
static bool stars_ready;

static void star_respawn(int i, bool anywhere)
{
    stars[i].x = (float)gfx_random(-1600, 1600) / 1000.0f;
    stars[i].y = (float)gfx_random(-1200, 1200) / 1000.0f;
    stars[i].z = anywhere ? (float)gfx_random(50, 1000) / 1000.0f : 1.0f;
}

static void draw_stars(Framebuffer *fb, int px, int py)
{
    if (!stars_ready) {
        for (int i = 0; i < N_STARS; i++)
            star_respawn(i, true);
        stars_ready = true;
    }
    int cx = 320 + (px - 320) / 2;
    int cy = 240 + (py - 240) / 2;
    for (int i = 0; i < N_STARS; i++) {
        stars[i].z -= 0.005f;
        if (stars[i].z <= 0.03f)
            star_respawn(i, false);
        int sx = cx + (int)(stars[i].x / stars[i].z * 160);
        int sy = cy + (int)(stars[i].y / stars[i].z * 160);
        if (!fb_inside(fb, sx, sy)) {
            star_respawn(i, false);
            continue;
        }
        float z = stars[i].z;
        uint8_t c = z < 0.25f ? C_WHITE : z < 0.5f ? C_CYAN : z < 0.75f ? C_SKY : C_NAVY;
        uint16_t size = z < 0.35f ? 2 : 1;
        fb_fill_rect(fb, (int16_t)sx, (int16_t)sy, size, size, c);
    }
}

static void menu_logo(Framebuffer *fb, uint32_t frame, int cx, int y0, int sx, int sy, int wave,
                      bool rainbow)
{
    const Font *f = gfx_vga();
    int w = f->width * sx;
    int n = (int)sizeof logo - 1;
    int x0 = cx - n * w / 2;
    for (int i = 0; i < n; i++) {
        int y = y0 + gfx_sin((int)frame * 4 + i * 22) * wave / 127;
        gfx_big_char(fb, x0 + i * w + sx - 1, y + sy - 1, f, (uint8_t)logo[i], sx, sy, C_NAVY, -1);
        gfx_big_char(fb, x0 + i * w, y, f, (uint8_t)logo[i], sx, sy, C_WHITE,
                     rainbow ? (int)frame / 4 + i : -1);
    }
}

static void draw_logo(Framebuffer *fb, uint32_t frame)
{
    menu_logo(fb, frame, fb->width / 2, 40, LOGO_SX, LOGO_SY, 12, true);
}

static void draw_menu(Framebuffer *fb, uint32_t frame, const DemoSection *sections, int count,
                      int selected)
{
    const Font *vga = gfx_vga();
    const Font *small = gfx_fortuna();
    for (int i = 0; i < count; i++) {
        const DemoSection *s = &sections[i];
        int y = MENU_Y + i * MENU_STEP;
        bool on = i == selected;
        bool ready = s->page_count > 0 || s->has_index;
        char key[12];
        snprintf(key, sizeof key, "%d", i + 1);
        if (on)
            gfx_text(fb, KEY_X - 20, y, vga, C_YELLOW, "►");
        gfx_text(fb, KEY_X, y, vga, on ? C_YELLOW : C_BLUE, key);
        gfx_text(fb, NAME_X, y, vga, !ready ? C_BLUE : on ? C_YELLOW : C_WHITE, s->name);
        gfx_text(fb, BLURB_X, y + 1, small, ready ? C_SKY : C_BLUE,
                 ready ? s->blurb : "coming soon");
    }
    if (frame / 36 % 2 == 0)
        gfx_text_center(fb, MENU_Y + count * MENU_STEP + 18, vga, C_YELLOW,
                        "Pick one: ↑ ↓ and Enter, its number, or a click");
}

void menu_draw(Framebuffer *fb, uint32_t frame, int pointer_x, int pointer_y,
               const DemoSection *sections, int count, int selected)
{
    fb_clear(fb, C_BLACK);
    draw_stars(fb, pointer_x, pointer_y);
    draw_logo(fb, frame);
    const Font *ibm = gfx_ibm();
    gfx_text_center(fb, 146, ibm, C_WHITE, "Fortuna Graphics Card running on a Pi Pico 2");
    gfx_text_center(fb, 166, gfx_fortuna(), C_SKY,
                    "https://github.com/fortuna-computers/fortuna-graphics-card");
    gfx_text_center(fb, 202, ibm, C_CYAN,
                    "640x480 · 848x480 (16:9) · 320x240  │  16 colors  │  "
                    "USB keyboard & mouse");
    gfx_text_center(fb, 222, ibm, C_SKY,
                    "SPI/UART · shapes · fonts · images · double buffering · windows");
    draw_menu(fb, frame, sections, count, selected);
    const Font *small = gfx_fortuna();
    int y = fb->height - small->height - 2;
    gfx_text(fb, 4, y, small, C_BLUE, "↑ ↓ choose    Enter open    Tab 4:3 / 16:9");
    gfx_text(fb, fb->width - 4 - gfx_text_width(small, "menu"), y, small, C_BLUE, "menu");
}

int menu_item_at(int x, int y, int count)
{
    if (x < MENU_X || y < MENU_Y - 4)
        return -1;
    int i = (y - MENU_Y + 4) / MENU_STEP;
    return i < count ? i : -1;
}
