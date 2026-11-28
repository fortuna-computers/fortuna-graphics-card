#include "animation.h"

#include "fortuna_client.h"
#include "picture.h"

// Appends one command; stops at the first one that doesn't fit.
#define ADD(builder, ...)                                       \
    do {                                                        \
        int n_ = builder(buf + len, max - len __VA_OPT__(,) __VA_ARGS__); \
        if (n_ < 0)                                             \
            return -1;                                          \
        len += (size_t)n_;                                      \
    } while (0)

// Start positions, steps, sizes and colors; mixed so the shapes cross.
static const AnimShape start[ANIMATION_SHAPES] = {
    { 100, 100,  3,  2, 20,  9, true  },
    { 300, 200, -2,  3, 30, 10, true  },
    { 500, 150,  4, -3, 15, 11, true  },
    { 200, 350, -3, -2, 25, 12, true  },
    { 450, 380,  2, -4, 18, 13, true  },
    { 580, 300, -4,  2, 12, 14, true  },
    {  60, 260,  2,  3, 40,  1, false },
    { 350,  60, -3,  2, 30,  2, false },
    { 150, 400,  4, -2, 24,  3, false },
    { 520,  60, -2, -3, 36,  4, false },
    { 260, 260,  3,  4, 20,  5, false },
    { 400, 300, -4, -3, 28,  6, false },
};

void animation_init(Animation *a)
{
    for (int i = 0; i < ANIMATION_SHAPES; i++)
        a->shapes[i] = start[i];
    a->drawn = false;
}

static int add_shape(uint8_t *buf, size_t max, const AnimShape *s, uint8_t color)
{
    if (s->circle)
        return fc_circle(buf, max, s->x, s->y, s->size, color, true);
    return fc_rect(buf, max, s->x, s->y, s->size, s->size, color, true);
}

// Reverses a step that would leave [lo, hi], so the shape bounces off the edge.
static void bounce(int16_t *pos, int16_t *step, int lo, int hi)
{
    int next = *pos + *step;
    if (next < lo || next > hi)
        *step = (int16_t)-*step;
    *pos = (int16_t)(*pos + *step);
}

static void move(AnimShape *s)
{
    // A circle's center keeps the radius from the edges; a rectangle's corner
    // keeps its size from the right and bottom edges.
    int lo = s->circle ? s->size : 0;
    int hi_x = PICTURE_WIDTH - 1 - s->size;
    int hi_y = PICTURE_HEIGHT - 1 - s->size;
    bounce(&s->x, &s->dx, lo, hi_x);
    bounce(&s->y, &s->dy, lo, hi_y);
}

int animation_frame(Animation *a, uint8_t *buf, size_t max)
{
    if (a == nullptr || buf == nullptr)
        return -1;
    size_t len = 0;
    if (!a->drawn) {
        ADD(fc_clear, 0);
    } else {
        // Erase everything first, so erasing one shape never cuts into
        // another that was already redrawn.
        for (int i = 0; i < ANIMATION_SHAPES; i++)
            ADD(add_shape, &a->shapes[i], 0);
        for (int i = 0; i < ANIMATION_SHAPES; i++)
            move(&a->shapes[i]);
    }
    for (int i = 0; i < ANIMATION_SHAPES; i++)
        ADD(add_shape, &a->shapes[i], a->shapes[i].color);
    a->drawn = true;
    return (int)len;
}

int animation_frame_buffered(Animation *a, uint8_t *buf, size_t max)
{
    if (a == nullptr || buf == nullptr)
        return -1;
    size_t len = 0;
    if (a->drawn)
        for (int i = 0; i < ANIMATION_SHAPES; i++)
            move(&a->shapes[i]);
    ADD(fc_clear, 0);
    for (int i = 0; i < ANIMATION_SHAPES; i++)
        ADD(add_shape, &a->shapes[i], a->shapes[i].color);
    ADD(fc_swap);
    a->drawn = true;
    return (int)len;
}
