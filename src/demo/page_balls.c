// Animations 2: bouncing balls in 640x240, where pixels are twice as tall as
// wide. They are simulated in square 640x480 units and drawn with y halved,
// as 2:1 ellipses, so they look round. Click to add one, right click to blow
// them away, the wheel changes gravity, S shakes them.
#include "gfx.h"
#include "pages.h"

#include <math.h>
#include <stdio.h>

enum {
    MAX_BALLS = 48,
    FLOOR = 2 * (240 - DEMO_FOOTER_HEIGHT - 6),   // in square units
    KEY_S = 0x16,
};

typedef struct {
    float x, y, vx, vy, r;
    uint8_t look;
} Ball;

static const uint8_t looks[][2] = {
    { C_RED, C_PINK },     { C_BLUE, C_CYAN },        { C_GREEN, C_LIME },
    { C_DARK_ORANGE, C_YELLOW }, { C_MAGENTA, C_VIOLET }, { C_NAVY, C_SKY },
    { C_ORANGE, C_YELLOW }, { C_SKY, C_WHITE },
};

static struct {
    Ball balls[MAX_BALLS];
    int count, next;
    float gravity;
    int pointer_x, pointer_y;   // framebuffer pixels
} sim;

static void add_ball(float x, float y)
{
    Ball *b = &sim.balls[sim.count < MAX_BALLS ? sim.count++ : sim.next++ % MAX_BALLS];
    *b = (Ball){ .x = x, .y = y, .vx = gfx_random_f(-6, 6), .vy = gfx_random_f(-8, 2),
                 .r = gfx_random_f(10, 30), .look = (uint8_t)gfx_random(0, 7) };
}

static void reset(void)
{
    sim.count = sim.next = 0;
    sim.gravity = 0.25f;
    for (int i = 0; i < 14; i++)
        add_ball(gfx_random_f(60, 580), gfx_random_f(60, 250));
}

static void bounce_walls(Ball *b)
{
    if (b->x < b->r) {
        b->x = b->r;
        b->vx = -b->vx * 0.9f;
    }
    if (b->x > 640 - b->r) {
        b->x = 640 - b->r;
        b->vx = -b->vx * 0.9f;
    }
    if (b->y < b->r) {
        b->y = b->r;
        b->vy = -b->vy * 0.9f;
    }
    if (b->y > FLOOR - b->r) {
        b->y = FLOOR - b->r;
        b->vy = -b->vy * 0.85f;
        b->vx *= 0.98f;
    }
}

// Elastic collision, mass ~ area.
static void collide(Ball *a, Ball *b)
{
    float dx = b->x - a->x, dy = b->y - a->y, rr = a->r + b->r;
    float d2 = dx * dx + dy * dy;
    if (d2 >= rr * rr || d2 < 0.0001f)
        return;
    float d = sqrtf(d2), nx = dx / d, ny = dy / d;
    float ma = a->r * a->r, mb = b->r * b->r;
    float overlap = rr - d;
    a->x -= nx * overlap * mb / (ma + mb);
    a->y -= ny * overlap * mb / (ma + mb);
    b->x += nx * overlap * ma / (ma + mb);
    b->y += ny * overlap * ma / (ma + mb);
    float vn = (b->vx - a->vx) * nx + (b->vy - a->vy) * ny;
    if (vn < 0) {
        float k = -1.9f * vn / (ma + mb);
        a->vx -= k * mb * nx;
        a->vy -= k * mb * ny;
        b->vx += k * ma * nx;
        b->vy += k * ma * ny;
    }
}

static void step(void)
{
    for (int i = 0; i < sim.count; i++) {
        Ball *b = &sim.balls[i];
        b->vy += sim.gravity;
        b->vx *= 0.999f;
        b->x += b->vx;
        b->y += b->vy;
        bounce_walls(b);
    }
    for (int i = 0; i < sim.count; i++)
        for (int j = i + 1; j < sim.count; j++)
            collide(&sim.balls[i], &sim.balls[j]);
}

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)full;
    if (frame == 0)
        reset();
    step();

    const int floor_y = FLOOR / 2 + 1;
    fb_clear(fb, C_BLACK);
    for (int x = 0; x < 640; x += 40)
        fb_line(fb, (int16_t)x, 0, (int16_t)x, (int16_t)floor_y, C_NAVY);
    for (int y = 0; y < floor_y; y += 20)
        fb_hline(fb, 0, (int16_t)y, 640, C_NAVY);
    fb_hline(fb, 0, (int16_t)floor_y, 640, C_BLUE);

    for (int i = 0; i < sim.count; i++) {
        const Ball *b = &sim.balls[i];
        int r = (int)b->r, x = (int)b->x, y = (int)b->y / 2;
        // The shadow on the floor: smaller the higher the ball is.
        int sr = (int)(b->r * (0.5f + 0.5f * b->y / (float)FLOOR));
        gfx_disc(fb, x, floor_y - 1, sr, 2, C_BLUE);
        gfx_disc(fb, x, y, r, r / 2, looks[b->look][0]);
        gfx_disc(fb, x - r / 3, y - r / 6, r / 3, r / 6, looks[b->look][1]);
        fb_hline(fb, (int16_t)(x - r / 3 - 1), (int16_t)(y - r / 6), 2, C_WHITE);
    }

    char line[96];
    snprintf(line, sizeof line, " BOUNCING BALLS │ 640x240 │ %d balls │ gravity %d ",
             sim.count, (int)lroundf(sim.gravity * 100));
    const Font *f = gfx_fortuna();
    gfx_text_bg(fb, 4, 4, f, C_YELLOW, C_BLACK, line);
    gfx_text_bg(fb, 4, 20, f, C_WHITE, C_BLACK,
                " click: add   right click: blast   wheel: gravity   S: shake ");
}

static void blast(float px, float py)
{
    for (int i = 0; i < sim.count; i++) {
        Ball *b = &sim.balls[i];
        float dx = b->x - px, dy = b->y - py, d = sqrtf(dx * dx + dy * dy) + 1;
        if (d < 300) {
            float k = 18.0f * (1 - d / 300) / d;
            b->vx += dx * k;
            b->vy += dy * k;
        }
    }
}

static void input(const InputEvent *ev)
{
    if (ev->type == INPUT_KEY) {
        if (ev->pressed && ev->hid == KEY_S)
            for (int i = 0; i < sim.count; i++) {
                sim.balls[i].vx += gfx_random_f(-10, 10);
                sim.balls[i].vy += gfx_random_f(-16, -4);
            }
        return;
    }
    if (ev->type != INPUT_MOUSE_BUTTON || !ev->pressed)
        return;
    float px = ev->x, py = ev->y * 2.0f;
    switch (ev->button) {
    case INPUT_BUTTON_LEFT: add_ball(px, py); break;
    case INPUT_BUTTON_RIGHT: blast(px, py); break;
    case INPUT_BUTTON_WHEEL_UP:
        sim.gravity = fminf(sim.gravity + 0.05f, 1.0f);
        break;
    case INPUT_BUTTON_WHEEL_DOWN:
        sim.gravity = fmaxf(sim.gravity - 0.05f, -0.5f);
        break;
    }
}

const DemoPage page_balls = { "Bouncing balls", FB_RES_640X240, true, draw, input };
