// Animations 3: STAR PATROL, a little arcade shooter in 320x240, double
// buffer. It plays itself (attract mode) until you take over: the mouse or
// A / D move the ship, a click or W fires. Waves of aliens swing in
// formation, dive at you and drop bombs; hits burst into sparks.
#include "api_art.h"
#include "gfx.h"
#include "pages.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    W = 320,
    FIELD_H = 240 - DEMO_FOOTER_HEIGHT,
    SHIP_Y = FIELD_H - 22,
    MAX_SHOTS = 6,
    MAX_BOMBS = 12,
    MAX_ALIENS = 18,
    MAX_SPARKS = 96,
    N_STARS = 50,
    IDLE_FRAMES = 300,     // no input for this long: the game plays itself again
    KEY_A = 0x04,
    KEY_D = 0x07,
    KEY_W = 0x1A,
};

// Two animation frames per alien kind, 12x8.
static const Sprite aliens[3][2] = {
    { { 12, 8, { "....9999....", "..99999999..", ".9933993399.", ".9999999999.",
                 "...99..99...", "..99.99.99..", ".99......99.", "............" } },
      { 12, 8, { "....9999....", "..99999999..", ".9933993399.", ".9999999999.",
                 "...99..99...", "..99.99.99..", "...99..99...", "............" } } },
    { { 12, 8, { "...6....6...", "....6..6....", "...666666...", "..66f66f66..",
                 ".6666666666.", ".6.666666.6.", ".6.6....6.6.", "....66.66..." } },
      { 12, 8, { "...6....6...", ".6..6..6..6.", ".6.666666.6.", ".666f66f666.",
                 ".6666666666.", "...666666...", "...6....6...", "..6......6.." } } },
    { { 12, 8, { "....cccc....", ".cccccccccc.", "cc.ee.ee.ecc", "cccccccccccc",
                 "..cc....cc..", ".cc.cccc.cc.", "cc........cc", "............" } },
      { 12, 8, { "....cccc....", ".cccccccccc.", "cce.ee.ee.cc", "cccccccccccc",
                 "..cc....cc..", ".cc.cccc.cc.", "..cc....cc..", "............" } } },
};
static const uint8_t spark_colors[3][3] = {
    { C_PINK, C_MAGENTA, C_VIOLET }, { C_LIME, C_GREEN, C_YELLOW }, { C_YELLOW, C_ORANGE, C_RED },
};

typedef struct {
    float x, y;
    bool live;
} Shot;

typedef struct {
    float x, y;            // top-left
    float home_x, home_y;  // place in the formation
    int kind;
    bool live;
    bool diving;
    float dive_t;
} Alien;

typedef struct {
    float x, y, vx, vy;
    int life;
    uint8_t color;
} Spark;

static struct {
    float ship_x;
    int lives, score, high, wave;
    int hit_timer;         // > 0: the ship blinks, can't be hit
    int wave_timer;        // > 0: "WAVE n" shows, the next wave waits
    int over_timer;        // > 0: game over, restarts at 0
    int reload;
    int idle;              // frames since the last input
    bool left, right, fire;
    int pointer_x;
    bool mouse;            // following the mouse
    Shot shots[MAX_SHOTS];
    Shot bombs[MAX_BOMBS];
    Alien aliens[MAX_ALIENS];
    Spark sparks[MAX_SPARKS];
    float star_y[N_STARS];
    int16_t star_x[N_STARS];
    uint32_t frame;
} g;

static bool attract(void)
{
    return g.idle >= IDLE_FRAMES;
}

static void burst(float x, float y, const uint8_t colors[3], int n)
{
    for (int i = 0, k = 0; i < MAX_SPARKS && k < n; i++) {
        if (g.sparks[i].life > 0)
            continue;
        float a = gfx_random_f(0, 6.2831853f), v = gfx_random_f(0.4f, 2.6f);
        g.sparks[i] = (Spark){ x, y, cosf(a) * v, sinf(a) * v, gfx_random(14, 34),
                               colors[k % 3] };
        k++;
    }
}

static void start_wave(void)
{
    g.wave++;
    g.wave_timer = 90;
    int n = 0;
    for (int row = 0; row < 3; row++)
        for (int col = 0; col < 6 && n < MAX_ALIENS; col++, n++)
            g.aliens[n] = (Alien){ .home_x = 50 + col * 36.0f, .home_y = 30 + row * 20.0f,
                                   .kind = row, .live = true };
    for (int i = 0; i < n; i++) {   // they fly in from above
        g.aliens[i].x = g.aliens[i].home_x;
        g.aliens[i].y = g.aliens[i].home_y - 140;
    }
}

static void new_game(void)
{
    g.lives = 3;
    g.score = 0;
    g.wave = 0;
    g.hit_timer = 0;
    g.over_timer = 0;
    g.ship_x = W / 2 - 8;
    for (int i = 0; i < MAX_SHOTS; i++)
        g.shots[i].live = false;
    for (int i = 0; i < MAX_BOMBS; i++)
        g.bombs[i].live = false;
    start_wave();
}

static void reset(void)
{
    g = (typeof(g)){ .high = g.high, .idle = IDLE_FRAMES };
    for (int i = 0; i < N_STARS; i++) {
        g.star_x[i] = (int16_t)gfx_random(0, W - 1);
        g.star_y[i] = gfx_random_f(0, FIELD_H);
    }
    new_game();
}

static void fire(void)
{
    if (g.reload > 0 || g.over_timer > 0)
        return;
    for (int i = 0; i < MAX_SHOTS; i++)
        if (!g.shots[i].live) {
            g.shots[i] = (Shot){ g.ship_x + 7, SHIP_Y - 4, true };
            g.reload = 8;
            return;
        }
}

// Attract mode: fire whenever an alien is overhead, steer under the nearest
// one in formation, and get out of the way of bombs and divers close by.
static void autopilot(float *move, bool *shoot)
{
    float center = g.ship_x + 8;
    float target = g.ship_x, best = 1e9f;
    *shoot = false;
    for (int i = 0; i < MAX_ALIENS; i++) {
        const Alien *a = &g.aliens[i];
        if (!a->live)
            continue;
        float dx = a->x + 6 - center;
        if (fabsf(dx) < 7)
            *shoot = true;
        if (!a->diving && fabsf(dx) < best) {
            best = fabsf(dx);
            target = a->x + 6 - 8;
        }
    }
    float danger = 0;   // where the nearest threat is, relative to the ship
    bool threat = false;
    for (int i = 0; i < MAX_BOMBS; i++) {
        const Shot *b = &g.bombs[i];
        if (b->live && b->y > SHIP_Y - 70 && b->y < SHIP_Y + 16 && fabsf(b->x - center) < 14) {
            danger = b->x - center;
            threat = true;
        }
    }
    for (int i = 0; i < MAX_ALIENS; i++) {
        const Alien *a = &g.aliens[i];
        if (a->live && a->diving && a->y > SHIP_Y - 70 && fabsf(a->x + 6 - center) < 24) {
            danger = a->x + 6 - center;
            threat = true;
        }
    }
    if (threat) {
        bool go_left = danger > 0 ? g.ship_x > 40 : g.ship_x > W - 56;
        target = g.ship_x + (go_left ? -40.0f : 40.0f);
    }
    float d = target - g.ship_x;
    *move = d > 3 ? 3 : d < -3 ? -3 : d;
}

static void move_ship(void)
{
    float move = 0;
    bool shoot = false;
    if (attract()) {
        autopilot(&move, &shoot);
    } else if (g.mouse) {
        float d = (float)g.pointer_x - 8 - g.ship_x;
        move = d > 4 ? 4 : d < -4 ? -4 : d;
        shoot = g.fire;
    } else {
        move = (g.right ? 3.0f : 0) - (g.left ? 3.0f : 0);
        shoot = g.fire;
    }
    g.ship_x += move;
    if (g.ship_x < 0)
        g.ship_x = 0;
    if (g.ship_x > W - 16)
        g.ship_x = W - 16;
    if (shoot)
        fire();
}

static void move_aliens(void)
{
    int live = 0;
    float sway = gfx_sin((int)g.frame) * 24.0f / 127;
    for (int i = 0; i < MAX_ALIENS; i++) {
        Alien *a = &g.aliens[i];
        if (!a->live)
            continue;
        live++;
        if (a->diving) {
            // A loop towards the ship, then back into formation from above.
            a->dive_t += 0.02f + 0.004f * (float)g.wave;
            a->x += sinf(a->dive_t * 6) * 2.2f + (g.ship_x - a->x) * 0.01f;
            a->y += 2.0f;
            if (a->y > FIELD_H) {
                a->y = -10;
                a->diving = false;
            }
        } else {
            float tx = a->home_x + sway, ty = a->home_y + sinf((float)g.frame * 0.05f + a->home_x) * 3;
            a->x += (tx - a->x) * 0.08f;
            a->y += (ty - a->y) * 0.08f;
            int dive_odds = 400 - g.wave * 40;
            if (g.wave_timer == 0 && gfx_random(0, dive_odds < 120 ? 120 : dive_odds) == 0) {
                a->diving = true;
                a->dive_t = 0;
            }
        }
        int bomb_odds = a->diving ? 70 : 420;
        if (g.wave_timer == 0 && g.over_timer == 0 && gfx_random(0, bomb_odds) == 0)
            for (int k = 0; k < MAX_BOMBS; k++)
                if (!g.bombs[k].live) {
                    g.bombs[k] = (Shot){ a->x + 6, a->y + 8, true };
                    break;
                }
    }
    if (live == 0 && g.over_timer == 0)
        start_wave();
}

static void hit_ship(void)
{
    burst(g.ship_x + 8, SHIP_Y + 8, spark_colors[2], 60);
    g.hit_timer = 100;
    if (--g.lives <= 0)
        g.over_timer = 180;
}

static void move_shots(void)
{
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &g.shots[i];
        if (!s->live)
            continue;
        s->y -= 5;
        if (s->y < 0)
            s->live = false;
        for (int k = 0; k < MAX_ALIENS && s->live; k++) {
            Alien *a = &g.aliens[k];
            if (a->live && s->x >= a->x && s->x < a->x + 12 && s->y >= a->y && s->y < a->y + 8) {
                a->live = s->live = false;
                burst(a->x + 6, a->y + 4, spark_colors[a->kind], 24);
                g.score += a->diving ? 50 : 10 * (3 - a->kind);
            }
        }
    }
    for (int i = 0; i < MAX_BOMBS; i++) {
        Shot *b = &g.bombs[i];
        if (!b->live)
            continue;
        b->y += 2.2f;
        if (b->y > FIELD_H)
            b->live = false;
        if (g.hit_timer == 0 && g.over_timer == 0 && b->y >= SHIP_Y + 2 && b->y < SHIP_Y + 16
            && b->x >= g.ship_x + 2 && b->x < g.ship_x + 14) {
            b->live = false;
            hit_ship();
        }
    }
    // Diving aliens ram the ship.
    for (int k = 0; k < MAX_ALIENS; k++) {
        Alien *a = &g.aliens[k];
        if (a->live && g.hit_timer == 0 && g.over_timer == 0 && a->y + 8 > SHIP_Y + 2
            && a->y < SHIP_Y + 14 && a->x + 12 > g.ship_x + 2 && a->x < g.ship_x + 14) {
            a->live = false;
            burst(a->x + 6, a->y + 4, spark_colors[a->kind], 24);
            hit_ship();
        }
    }
}

static void step(void)
{
    g.frame++;
    if (g.idle < IDLE_FRAMES)
        g.idle++;
    if (g.reload > 0)
        g.reload--;
    if (g.hit_timer > 0)
        g.hit_timer--;
    if (g.wave_timer > 0)
        g.wave_timer--;
    if (g.over_timer > 0 && --g.over_timer == 0)
        new_game();
    if (g.score > g.high)
        g.high = g.score;
    if (g.over_timer == 0)
        move_ship();
    move_aliens();
    move_shots();
    for (int i = 0; i < MAX_SPARKS; i++) {
        Spark *p = &g.sparks[i];
        if (p->life > 0) {
            p->x += p->vx;
            p->y += p->vy;
            p->vy += 0.03f;
            p->life--;
        }
    }
    for (int i = 0; i < N_STARS; i++) {
        g.star_y[i] += 0.3f + (float)(i % 3) * 0.5f;
        if (g.star_y[i] >= FIELD_H)
            g.star_y[i] -= FIELD_H;
    }
}

static void draw_hud(Framebuffer *fb)
{
    const Font *f = gfx_fortuna();
    char text[32];
    snprintf(text, sizeof text, "SCORE %05d", g.score);
    gfx_text(fb, 4, 2, f, C_WHITE, text);
    snprintf(text, sizeof text, "HI %05d", g.high);
    gfx_text(fb, W / 2 - gfx_text_width(f, text) / 2, 2, f, C_YELLOW, text);
    for (int i = 0; i < g.lives - 1; i++)
        sprite_draw(fb, W - 14 - i * 12, 2, &art_rocket, 1, false, false, 0);
    if (attract() && g.frame / 30 % 2 == 0)
        gfx_text_center(fb, FIELD_H - 54, f, C_SKY, "DEMO PLAY · mouse or A D W");
    const Font *vga = gfx_vga();
    if (g.over_timer > 0) {
        const char *over = "GAME OVER";
        int x = (W - (int)strlen(over) * 16) / 2;
        gfx_big_text(fb, x + 2, 92, vga, over, 2, 2, C_NAVY);
        for (int i = 0; over[i] != '\0'; i++)
            gfx_big_char(fb, x + i * 16, 90, vga, (uint8_t)over[i], 2, 2, C_WHITE,
                         (int)g.frame / 3 + i);
    } else if (g.wave_timer > 0) {
        snprintf(text, sizeof text, "WAVE %d", g.wave);
        int x = (W - (int)strlen(text) * 16) / 2;
        gfx_big_text(fb, x + 2, 92, vga, text, 2, 2, C_NAVY);
        gfx_big_text(fb, x, 90, vga, text, 2, 2, C_YELLOW);
    }
}

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)full;
    if (frame == 0)
        reset();
    step();
    fb_clear(fb, C_BLACK);
    for (int i = 0; i < N_STARS; i++)
        fb_set_pixel(fb, g.star_x[i], (int16_t)g.star_y[i],
                     i % 3 == 0 ? C_NAVY : i % 3 == 1 ? C_BLUE : C_SKY);
    int anim = (int)(g.frame / 16 % 2);
    for (int i = 0; i < MAX_ALIENS; i++)
        if (g.aliens[i].live)
            sprite_draw(fb, (int)g.aliens[i].x, (int)g.aliens[i].y, &aliens[g.aliens[i].kind][anim],
                        1, false, false, 0);
    for (int i = 0; i < MAX_SHOTS; i++)
        if (g.shots[i].live)
            fb_fill_rect(fb, (int16_t)g.shots[i].x, (int16_t)g.shots[i].y, 2, 5, C_YELLOW);
    for (int i = 0; i < MAX_BOMBS; i++)
        if (g.bombs[i].live) {
            uint8_t c = g.frame / 4 % 2 ? C_RED : C_ORANGE;
            fb_fill_rect(fb, (int16_t)(g.bombs[i].x - 1), (int16_t)g.bombs[i].y, 3, 3, c);
        }
    for (int i = 0; i < MAX_SPARKS; i++)
        if (g.sparks[i].life > 0)
            fb_set_pixel(fb, (int16_t)g.sparks[i].x, (int16_t)g.sparks[i].y,
                         g.sparks[i].life < 8 ? C_NAVY : g.sparks[i].color);
    if (g.over_timer == 0 && (g.hit_timer == 0 || g.frame / 4 % 2 == 0)) {
        sprite_draw(fb, (int)g.ship_x, SHIP_Y, &art_rocket, 1, false, false, 0);
        // The exhaust flickers.
        fb_fill_rect(fb, (int16_t)(g.ship_x + 7), (int16_t)(SHIP_Y + 16), 2,
                     (uint16_t)(2 + g.frame % 3), g.frame % 2 ? C_ORANGE : C_YELLOW);
    }
    draw_hud(fb);
}

static void input(const InputEvent *ev)
{
    g.idle = 0;
    if (ev->type == INPUT_KEY) {
        if (ev->hid == KEY_A)
            g.left = ev->pressed;
        else if (ev->hid == KEY_D)
            g.right = ev->pressed;
        else if (ev->hid == KEY_W)
            g.fire = ev->pressed;
        g.mouse = false;
        return;
    }
    g.mouse = true;
    g.pointer_x = ev->x;
    if (ev->type == INPUT_MOUSE_BUTTON && ev->button == INPUT_BUTTON_LEFT)
        g.fire = ev->pressed;
}

const DemoPage page_game = { "Star Patrol", FB_RES_320X240, true, draw, input };
