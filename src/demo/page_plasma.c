// Animations 1: a plasma in 320x240, every pixel every frame, written
// straight into the framebuffer bytes. Rings spread out from the mouse
// pointer; a click changes the colors, the wheel the speed.
#include "gfx.h"
#include "pages.h"

#include <math.h>
#include <stdio.h>

enum { W = 320, H = 240 };

static const uint8_t palettes[][16] = {
    { 0, 1, 3, 5, 7, 15, 14, 12, 10, 8, 9, 11, 13, 6, 4, 2 },        // rainbow
    { 0, 1, 1, 3, 3, 5, 5, 7, 15, 7, 5, 5, 3, 3, 1, 1 },             // ocean
    { 0, 8, 8, 10, 10, 12, 12, 14, 15, 14, 12, 12, 10, 10, 8, 8 },   // fire
    { 0, 2, 2, 4, 4, 6, 6, 14, 15, 14, 6, 6, 4, 4, 2, 2 },           // toxic
};
static const char *const palette_names[] = { "rainbow", "ocean", "fire", "toxic" };
enum { PALETTES = sizeof palettes / sizeof palettes[0] };

static struct {
    int palette;
    int speed;
    int pointer_x, pointer_y;
    int t;
} plasma;

// Ring phase for a squared distance d2 from the pointer: dist[d2 >> 4] =
// sqrt(d2) * 3 (wrapping); (319^2 + 239^2) >> 4 = 9930. In the demo's
// scratch memory, so built again each time the page is entered.
enum { DIST_SIZE = 9936 };
static uint8_t *dist;
static uint8_t usin[256];   // 0..254

static bool build_tables(void)
{
    dist = gfx_scratch(DIST_SIZE);
    if (dist == nullptr)
        return false;
    for (int i = 0; i < DIST_SIZE; i++)
        dist[i] = (uint8_t)(int)(sqrtf((float)i * 16.0f) * 3.0f);
    for (int i = 0; i < 256; i++)
        usin[i] = (uint8_t)(127 + gfx_sin(i));
    return true;
}

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)full;
    if (frame == 0 && !build_tables())
        return;
    if (dist == nullptr)
        return;
    if (frame == 0) {
        plasma.palette = 0;
        plasma.speed = 2;
        plasma.pointer_x = W / 2;
        plasma.pointer_y = H / 2;
        plasma.t = 0;
    }
    plasma.t += plasma.speed;
    const int t = plasma.t;
    const int h = H - DEMO_FOOTER_HEIGHT;

    static uint16_t ax[W];
    static uint32_t dxx[W];
    static uint8_t ay[H];
    static uint32_t dyy[H];
    for (int x = 0; x < W; x++) {
        ax[x] = (uint16_t)(usin[(x * 3 / 2 + t) & 255] + usin[(x / 2 - t * 2) & 255]);
        dxx[x] = (uint32_t)((x - plasma.pointer_x) * (x - plasma.pointer_x));
    }
    for (int y = 0; y < h; y++) {
        ay[y] = usin[(y * 2 + t * 3 / 2) & 255];
        dyy[y] = (uint32_t)((y - plasma.pointer_y) * (y - plasma.pointer_y));
    }

    const uint8_t *pal = palettes[plasma.palette];
    const int shift = t / 2;
    for (int y = 0; y < h; y++) {
        uint8_t *p = fb->pixels + (size_t)y * fb->stride;
        const int base = ay[y];
        const uint32_t dy = dyy[y];
        const int diag = y + t;
        for (int x = 0; x < W; x += 2) {
            int v0 = ax[x] + base + usin[(x + diag) & 255]
                   + usin[(dist[(dxx[x] + dy) >> 4] - t * 4) & 255];
            int v1 = ax[x + 1] + base + usin[(x + 1 + diag) & 255]
                   + usin[(dist[(dxx[x + 1] + dy) >> 4] - t * 4) & 255];
            *p++ = (uint8_t)(pal[((v0 >> 5) + shift) & 15] << 4 | pal[((v1 >> 5) + shift) & 15]);
        }
    }
    fb_count_pixels(fb, (uint64_t)W * h);

    const Font *f = gfx_fortuna();
    char line[48];
    gfx_text_bg(fb, 4, 4, f, C_YELLOW, C_BLACK, " PLASMA │ 320x240 ");
    snprintf(line, sizeof line, " click: %s  wheel: speed %d ", palette_names[plasma.palette],
             plasma.speed);
    gfx_text_bg(fb, 4, 20, f, C_WHITE, C_BLACK, line);
    gfx_text_bg(fb, 4, 36, f, C_WHITE, C_BLACK, " move the mouse ");
}

static void input(const InputEvent *ev)
{
    if (ev->type == INPUT_KEY)
        return;
    plasma.pointer_x = ev->x;
    plasma.pointer_y = ev->y;
    if (ev->type != INPUT_MOUSE_BUTTON || !ev->pressed)
        return;
    if (ev->button == INPUT_BUTTON_LEFT || ev->button == INPUT_BUTTON_RIGHT)
        plasma.palette = (plasma.palette + 1) % PALETTES;
    else if (ev->button == INPUT_BUTTON_WHEEL_UP && plasma.speed < 8)
        plasma.speed++;
    else if (ev->button == INPUT_BUTTON_WHEEL_DOWN && plasma.speed > 0)
        plasma.speed--;
}

const DemoPage page_plasma = { "Plasma", FB_RES_320X240, true, draw, input };
