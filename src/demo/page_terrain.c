// 3D 2: a flight over a wireframe landscape, 640x480, double buffer. The
// ground is a grid of heights drawn from the front to the back with a
// "floating horizon": each screen column remembers the highest ground drawn
// so far, and lines behind it are skipped, so hills hide what is behind
// them without filling anything. The mouse steers, the wheel changes the
// speed.
#include "gfx.h"
#include "pages.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    GX = 30,          // grid columns
    GZ = 22,          // grid rows, near to far
    CELL = 40,        // world units between grid points
    HORIZON = 170,
    FOCAL = 300,
    N_STARS = 60,
};

static const float WATER = -8.0f;

static struct {
    float cam_x, cam_z;
    float speed, steer;
    int16_t stars[N_STARS][2];
} t;

// Sine of an angle in radians from the demo's 256-step table: sinf is
// done in software on the Pico, and 660 heights a frame need three each.
static float table_sin(float rad)
{
    return (float)gfx_sin((int)(rad * 40.743665f)) / 127.0f;
}

static float height(float x, float z)
{
    float h = 46.0f * table_sin(x * 0.011f) * table_sin(z * 0.009f + 1.5707963f)
            + 28.0f * table_sin(x * 0.023f + z * 0.017f)
            + 12.0f * table_sin(z * 0.041f - x * 0.007f + 1.5707963f);
    return h < WATER ? WATER : h;
}

static uint8_t height_color(float h, bool far)
{
    if (h <= WATER + 0.5f)
        return far ? C_NAVY : C_BLUE;
    if (h < 22)
        return far ? C_DARK_GREEN : C_GREEN;
    if (h < 50)
        return far ? C_GREEN : C_LIME;
    return far ? C_SKY : C_WHITE;
}

static void reset(void)
{
    t.cam_x = 0;
    t.cam_z = 0;
    t.speed = 4;
    t.steer = 0;
    for (int i = 0; i < N_STARS; i++) {
        t.stars[i][0] = (int16_t)gfx_random(0, 639);
        t.stars[i][1] = (int16_t)gfx_random(0, HORIZON - 30);
    }
}

static void draw_sky(Framebuffer *fb, uint32_t frame)
{
    for (int i = 0; i < N_STARS; i++)
        fb_set_pixel(fb, t.stars[i][0], t.stars[i][1], (i + (int)frame / 20) % 7 ? C_NAVY : C_WHITE);
    gfx_disc(fb, 470, 84, 30, 30, C_YELLOW);   // a crescent moon
    gfx_disc(fb, 481, 76, 26, 26, C_BLACK);
    // Bands of haze above the horizon.
    for (int k = 0; k < 4; k++)
        fb_hline(fb, 0, (int16_t)(HORIZON - 2 - k * k * 3), 640, k < 2 ? C_VIOLET : C_NAVY);
}

// The floating horizon: per column, the highest (smallest) y drawn so far.
static int16_t horizon_y[640];

// A line whose pixels show only above the horizon.
static void masked_line(Framebuffer *fb, int x0, int y0, int x1, int y1, uint8_t color)
{
    // The nearest rows reach far below the screen: nothing to walk there.
    if ((y0 >= fb->height && y1 >= fb->height) || (x0 < 0 && x1 < 0) || (x0 >= 640 && x1 >= 640))
        return;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (x0 >= 0 && x0 < 640 && y0 >= 0 && y0 < horizon_y[x0])
            fb_set_pixel(fb, (int16_t)x0, (int16_t)y0, color);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

// Raises the horizon to a segment of the row just drawn.
static void raise_horizon(int x0, int y0, int x1, int y1)
{
    if (x0 > x1) {
        int tx = x0, ty = y0;
        x0 = x1;
        y0 = y1;
        x1 = tx;
        y1 = ty;
    }
    for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < 640; x++) {
        int y = x1 == x0 ? y0 : y0 + (y1 - y0) * (x - x0) / (x1 - x0);
        if (y < horizon_y[x])
            horizon_y[x] = (int16_t)(y < 0 ? 0 : y);
    }
}

static void draw_ground(Framebuffer *fb)
{
    static int16_t px[GZ][GX], py[GZ][GX];
    static float hs[GZ][GX];
    float base_x = floorf(t.cam_x / CELL) * CELL - (float)(GX / 2 * CELL);
    // The nearest row stays one to two cells ahead, never right at the eye.
    float base_z = floorf(t.cam_z / CELL) * CELL + 2 * CELL;
    float cam_y = height(t.cam_x, t.cam_z + 2 * CELL);
    cam_y = (cam_y < 0 ? 0 : cam_y) + 130;
    for (int j = 0; j < GZ; j++)
        for (int i = 0; i < GX; i++) {
            float wx = base_x + (float)i * CELL, wz = base_z + (float)j * CELL;
            float h = height(wx, wz);
            float rz = wz - t.cam_z;
            hs[j][i] = h;
            px[j][i] = (int16_t)(320 + (wx - t.cam_x) * FOCAL / rz);
            py[j][i] = (int16_t)(HORIZON + (cam_y - h) * FOCAL / rz);
        }
    for (int x = 0; x < 640; x++)
        horizon_y[x] = (int16_t)fb->height;
    // Front to back: each row, and the lines joining it to the row before.
    for (int j = 0; j < GZ; j++) {
        bool far = j > GZ / 2;
        for (int i = 0; i < GX; i++) {
            if (i + 1 < GX)
                masked_line(fb, px[j][i], py[j][i], px[j][i + 1], py[j][i + 1],
                            height_color((hs[j][i] + hs[j][i + 1]) * 0.5f, far));
            if (j > 0)
                masked_line(fb, px[j - 1][i], py[j - 1][i], px[j][i], py[j][i],
                            height_color((hs[j - 1][i] + hs[j][i]) * 0.5f, far));
        }
        for (int i = 0; i + 1 < GX; i++)
            raise_horizon(px[j][i], py[j][i], px[j][i + 1], py[j][i + 1]);
    }
}

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)full;
    if (frame == 0)
        reset();
    t.cam_z += t.speed;
    t.cam_x += t.steer;
    fb_clear(fb, C_BLACK);
    draw_sky(fb, frame);
    draw_ground(fb);
    char line[80];
    snprintf(line, sizeof line, " FLY-OVER │ %d x %d grid, hidden lines │ speed %d ",
             GX, GZ, (int)t.speed);
    gfx_text_bg(fb, 6, 6, gfx_ibm(), C_YELLOW, C_BLACK, line);
    gfx_text_bg(fb, 6, 24, gfx_fortuna(), C_WHITE, C_BLACK,
                " mouse left / right: steer   wheel: speed ");
}

static void input(const InputEvent *ev)
{
    if (ev->type == INPUT_KEY)
        return;
    t.steer = (float)(ev->x - 320) / 40.0f;
    if (ev->type != INPUT_MOUSE_BUTTON || !ev->pressed)
        return;
    if (ev->button == INPUT_BUTTON_WHEEL_UP && t.speed < 12)
        t.speed += 1;
    else if (ev->button == INPUT_BUTTON_WHEEL_DOWN && t.speed > 0)
        t.speed -= 1;
}

const DemoPage page_terrain = { "Fly-over", FB_RES_640X480, true, draw, input };
