// 3D 2: a flight over a wireframe landscape, 640x480, double buffer. The
// ground is a grid of heights drawn from the back to the front, each cell
// filled black before its lines are drawn, so hills hide what is behind
// them. The mouse steers, the wheel changes the speed.
#include "gfx.h"
#include "pages.h"

#include <math.h>
#include <stdio.h>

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

static float height(float x, float z)
{
    float h = 46.0f * sinf(x * 0.011f) * cosf(z * 0.009f)
            + 28.0f * sinf(x * 0.023f + z * 0.017f)
            + 12.0f * cosf(z * 0.041f - x * 0.007f);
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
    for (int j = GZ - 2; j >= 0; j--) {
        bool far = j > GZ / 2;
        for (int i = 0; i < GX - 1; i++) {
            FbPoint quad[4] = {
                { px[j][i], py[j][i] }, { px[j][i + 1], py[j][i + 1] },
                { px[j + 1][i + 1], py[j + 1][i + 1] }, { px[j + 1][i], py[j + 1][i] },
            };
            fb_fill_polygon(fb, quad, 4, C_BLACK);
            // All four sides: the fill covered the far one, drawn before.
            for (int k = 0; k < 4; k++) {
                static const int8_t corner[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
                int ja = j + corner[k][0], ia = i + corner[k][1];
                int jb = j + corner[(k + 1) % 4][0], ib = i + corner[(k + 1) % 4][1];
                uint8_t c = height_color((hs[ja][ia] + hs[jb][ib]) * 0.5f, far);
                fb_line(fb, px[ja][ia], py[ja][ia], px[jb][ib], py[jb][ib], c);
            }
        }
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
