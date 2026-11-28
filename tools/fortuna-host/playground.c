#include "playground.h"

// Appends one command; stops at the first one that doesn't fit.
#define ADD(builder, ...)                                                    \
    do {                                                                     \
        int n_ = builder(buf + len, max - len __VA_OPT__(,) __VA_ARGS__);    \
        if (n_ < 0)                                                          \
            return -1;                                                       \
        len += (size_t)n_;                                                   \
    } while (0)

enum {
    BACKGROUND = 0,
    FRAME_COLOR = 15,
    FRAME_GAP = 3,            // pixels between the shape and the drag frame
    MIN_RADIUS = 6,
    MAX_RADIUS = 120,
    WHEEL_STEP = 4,
    SPEED = 240,              // pixels per second with an arrow held
    SLOW_SPEED = 30,          // with Shift
};

// USB HID key codes.
enum {
    KEY_ESCAPE = 0x29,
    KEY_TAB = 0x2B,
    KEY_SPACE = 0x2C,
    KEY_RIGHT = 0x4F,
    KEY_LEFT = 0x50,
    KEY_DOWN = 0x51,
    KEY_UP = 0x52,
};

enum { ARROW_RIGHT = 1, ARROW_LEFT = 2, ARROW_DOWN = 4, ARROW_UP = 8 };

void playground_init(Playground *p, int16_t width, int16_t height)
{
    *p = (Playground){
        .x = (double)(width / 2),
        .y = (double)(height / 2),
        .radius = 30,
        .color = 12,
        .width = width,
        .height = height,
        .dirty = true,
    };
}

static void next_color(Playground *p)
{
    p->color = (uint8_t)(p->color % 15 + 1);   // 1..15: never the black background
    p->dirty = true;
}

static uint8_t arrow_bit(uint8_t hid)
{
    switch (hid) {
    case KEY_RIGHT: return ARROW_RIGHT;
    case KEY_LEFT:  return ARROW_LEFT;
    case KEY_DOWN:  return ARROW_DOWN;
    case KEY_UP:    return ARROW_UP;
    default:        return 0;
    }
}

static void key(Playground *p, const FcEvent *ev)
{
    p->slow = (ev->modifiers & 1) != 0;   // Shift
    uint8_t arrow = arrow_bit(ev->key.hid);
    if (arrow != 0) {
        p->arrows = (uint8_t)(ev->pressed ? p->arrows | arrow : p->arrows & ~arrow);
        return;
    }
    if (!ev->pressed)
        return;
    switch (ev->key.hid) {
    case KEY_ESCAPE:
        p->quit = true;
        break;
    case KEY_SPACE:
        next_color(p);
        break;
    case KEY_TAB:
        p->circle = !p->circle;
        p->dirty = true;
        break;
    default:
        break;
    }
}

static bool hits_shape(const Playground *p, int x, int y)
{
    double dx = x - p->x;
    double dy = y - p->y;
    double r = p->radius;
    if (p->circle)
        return dx * dx + dy * dy <= r * r;
    return dx >= -r && dx <= r && dy >= -r && dy <= r;
}

static void button(Playground *p, const FcEvent *ev)
{
    const FcMouseButton *b = &ev->mouse_button;
    switch (b->button) {
    case FC_BUTTON_LEFT:
        if (ev->pressed && hits_shape(p, b->x, b->y)) {
            p->dragging = true;
            p->grab_dx = (int16_t)(b->x - (int)p->x);
            p->grab_dy = (int16_t)(b->y - (int)p->y);
            p->dirty = true;
        } else if (!ev->pressed && p->dragging) {
            p->dragging = false;
            p->dirty = true;
        }
        break;
    case FC_BUTTON_RIGHT:
        if (ev->pressed && hits_shape(p, b->x, b->y))
            next_color(p);
        break;
    case FC_BUTTON_WHEEL_UP:
        if (p->radius + WHEEL_STEP <= MAX_RADIUS) {
            p->radius += WHEEL_STEP;
            p->dirty = true;
        }
        break;
    case FC_BUTTON_WHEEL_DOWN:
        if (p->radius - WHEEL_STEP >= MIN_RADIUS) {
            p->radius -= WHEEL_STEP;
            p->dirty = true;
        }
        break;
    default:
        break;
    }
}

static void move_to(Playground *p, double x, double y)
{
    x = x < 0 ? 0 : x > p->width - 1 ? p->width - 1 : x;
    y = y < 0 ? 0 : y > p->height - 1 ? p->height - 1 : y;
    if ((int)x != (int)p->x || (int)y != (int)p->y)
        p->dirty = true;
    p->x = x;
    p->y = y;
}

void playground_event(Playground *p, const FcEvent *ev)
{
    switch (ev->type) {
    case FC_EV_KEYBOARD:
        key(p, ev);
        break;
    case FC_EV_MOUSE_BUTTON:
        button(p, ev);
        break;
    case FC_EV_MOUSE_MOTION:
        if (p->dragging)
            move_to(p, ev->mouse_motion.x - p->grab_dx, ev->mouse_motion.y - p->grab_dy);
        break;
    default:
        break;
    }
}

void playground_tick(Playground *p, double seconds)
{
    if (p->arrows == 0)
        return;
    double step = (p->slow ? SLOW_SPEED : SPEED) * seconds;
    double dx = ((p->arrows & ARROW_RIGHT) ? step : 0) - ((p->arrows & ARROW_LEFT) ? step : 0);
    double dy = ((p->arrows & ARROW_DOWN) ? step : 0) - ((p->arrows & ARROW_UP) ? step : 0);
    move_to(p, p->x + dx, p->y + dy);
}

int playground_draw(Playground *p, uint8_t *buf, size_t max)
{
    if (!p->dirty)
        return 0;
    size_t len = 0;
    if (p->drawn)
        ADD(fc_rect, p->box_x, p->box_y, p->box_size, p->box_size, BACKGROUND, true);
    else
        ADD(fc_clear, BACKGROUND);

    int16_t x = (int16_t)p->x;
    int16_t y = (int16_t)p->y;
    int16_t r = (int16_t)p->radius;
    if (p->circle)
        ADD(fc_circle, x, y, (uint16_t)r, p->color, true);
    else
        ADD(fc_rect, (int16_t)(x - r), (int16_t)(y - r), (uint16_t)(2 * r + 1),
            (uint16_t)(2 * r + 1), p->color, true);
    int16_t f = (int16_t)(r + FRAME_GAP);
    if (p->dragging)
        ADD(fc_rect, (int16_t)(x - f), (int16_t)(y - f), (uint16_t)(2 * f + 1),
            (uint16_t)(2 * f + 1), FRAME_COLOR, false);

    // Next time, erase everything a shape of this size could have covered.
    p->box_x = (int16_t)(x - f);
    p->box_y = (int16_t)(y - f);
    p->box_size = (uint16_t)(2 * f + 1);
    p->drawn = true;
    p->dirty = false;
    return (int)len;
}
