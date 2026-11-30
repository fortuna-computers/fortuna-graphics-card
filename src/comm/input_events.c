#include "input_events.h"

#include "bytes.h"
#include "events.h"
#include "input/input_core.h"
#include "memmap/memmap.h"

#include <stdint.h>

enum { KEY_EVENT_MAX_SIZE = 6, BUTTON_EVENT_SIZE = 6, MOTION_EVENT_SIZE = 10 };

static bool motion_on;

void input_events_reset(void)
{
    motion_on = false;
}

void input_events_set_motion(bool on)
{
    motion_on = on;
}

// UTF-8 for c into out (at most 4 bytes); 0 becomes a single zero byte.
static size_t put_utf8(uint8_t *out, uint32_t c)
{
    if (c < 0x80) {
        out[0] = (uint8_t)c;
        return 1;
    }
    if (c < 0x800) {
        out[0] = (uint8_t)(0xC0 | c >> 6);
        out[1] = (uint8_t)(0x80 | (c & 0x3F));
        return 2;
    }
    if (c < 0x10000) {
        out[0] = (uint8_t)(0xE0 | c >> 12);
        out[1] = (uint8_t)(0x80 | (c >> 6 & 0x3F));
        out[2] = (uint8_t)(0x80 | (c & 0x3F));
        return 3;
    }
    out[0] = (uint8_t)(0xF0 | c >> 18);
    out[1] = (uint8_t)(0x80 | (c >> 12 & 0x3F));
    out[2] = (uint8_t)(0x80 | (c >> 6 & 0x3F));
    out[3] = (uint8_t)(0x80 | (c & 0x3F));
    return 4;
}

static void send_key(const InputEvent *ev)
{
    uint8_t e[KEY_EVENT_MAX_SIZE];
    e[0] = event_header(EVENT_KEYBOARD, ev->pressed, ev->modifiers);
    e[1] = ev->hid;
    size_t len = 2 + put_utf8(&e[2], ev->ch);
    event_push(e, len);
}

static void send_button(const InputEvent *ev)
{
    uint8_t e[BUTTON_EVENT_SIZE];
    e[0] = event_header(EVENT_MOUSE_BUTTON, ev->pressed, ev->modifiers);
    e[1] = ev->button;
    put_u16(&e[2], (uint16_t)ev->x);
    put_u16(&e[4], (uint16_t)ev->y);
    event_push(e, sizeof e);
}

static void send_motion(const InputEvent *ev)
{
    uint8_t e[MOTION_EVENT_SIZE];
    e[0] = event_header(EVENT_MOUSE_MOTION, false, ev->modifiers);
    put_u16(&e[1], (uint16_t)ev->x);
    put_u16(&e[3], (uint16_t)ev->y);
    put_u16(&e[5], (uint16_t)ev->dx);
    put_u16(&e[7], (uint16_t)ev->dy);
    e[9] = ev->buttons;
    event_push(e, sizeof e);
}

static int16_t add_saturated(int16_t a, int16_t b)
{
    int sum = a + b;
    return (int16_t)(sum > INT16_MAX ? INT16_MAX : sum < INT16_MIN ? INT16_MIN : sum);
}

bool input_events_forward(void)
{
    InputEvent ev;
    InputEvent motion;
    bool have_motion = false;
    while (input_next_event(&ev)) {
        if (ev.type == INPUT_MOUSE_MOTION) {
            if (!motion_on)
                continue;
            if (have_motion && ev.modifiers == motion.modifiers) {
                ev.dx = add_saturated(motion.dx, ev.dx);
                ev.dy = add_saturated(motion.dy, ev.dy);
            } else if (have_motion) {
                send_motion(&motion);
            }
            motion = ev;
            have_motion = true;
            continue;
        }
        if (have_motion) {
            send_motion(&motion);
            have_motion = false;
        }
        if (memmap_is_key(&ev))
            return true;
        if (ev.type == INPUT_KEY)
            send_key(&ev);
        else
            send_button(&ev);
    }
    if (have_motion)
        send_motion(&motion);
    return false;
}
