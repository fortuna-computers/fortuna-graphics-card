#include "input_events.h"

#include "bytes.h"
#include "drag.h"
#include "events.h"
#include "gui/windows.h"
#include "gui/zones.h"
#include "input/input_core.h"
#include "output/output.h"
#include "resize.h"

#include <stdint.h>
#include <stdio.h>

enum { KEY_EVENT_MAX_SIZE = 9, BUTTON_EVENT_SIZE = 10, MOTION_EVENT_SIZE = 14 };

enum { KEY_ESCAPE = 0x29 };   // HID usage: cancels a drag or a resize

// Outside GUI mode the whole screen is window 0, part client, in screen
// coordinates (protocol.md § Events).
enum { SCREEN_WINDOW = 0 };

// Buttons that can be held (the wheel's never are).
enum { HELD_BUTTONS = 1 << INPUT_BUTTON_LEFT | 1 << INPUT_BUTTON_RIGHT | 1 << INPUT_BUTTON_MIDDLE };

// Double click (protocol.md § Events): a press of the same button within
// this time and distance of the previous press, on the same window and
// part, carries flags bit 5. 400 ms at 60 Hz; the clock is the VSync count,
// read when core 0 turns the input into events. Move zones too: their
// first press drags as usual but counts, unless the drag moved the window;
// their second press is sent (frame part) instead of dragging.
enum { DOUBLE_CLICK_VSYNCS = 24, DOUBLE_CLICK_DISTANCE = 4, EVENT_FLAG_DOUBLE = 0x20 };

static bool motion_on;   // graphics mode (window 0); GUI mode asks the window table

// The last press that can start a double click: sent as a mouse-button
// event, or a move zone's (move_zone); armed = false after a double click,
// so a third press starts over.
static struct {
    bool armed;
    bool move_zone;
    uint8_t button;
    uint16_t window;
    GuiPart part;
    int16_t x, y;   // screen coordinates
    uint32_t vsync;
} first_press;

void input_events_reset(void)
{
    motion_on = false;
    first_press.armed = false;
    drag_reset();
    resize_reset();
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

// Where a keyboard or mouse event goes: a window and part, and the
// pointer in that part's coordinates.
typedef struct {
    uint16_t window;
    GuiPart part;
    int16_t x, y;
} Target;

// GUI mode: the window and part a held mouse button was pressed on (the
// implicit grab), the frame button the left button holds, and each held
// key's window, so releases go where their presses went.
enum { HELD_KEYS = 16 };   // 6 keys of a boot keyboard plus 8 modifiers, with room

static struct {
    bool grabbed;
    bool grab_lost;        // the grab's window went away: its events are dropped
    uint16_t grab_window;
    GuiPart grab_part;
    bool on_zone_button;   // the left press hit a button zone: its release says "inside"
    GuiZone zone_button;   // as it was at the press (the set may change meanwhile)
    bool on_move_zone;     // the left press hit a move zone: the card drags
    uint8_t resize_zone;   // the left press hit this resize zone (0: none): the card resizes
    bool quiet;            // a drag's or resize's: no mouse events until every button is up
    bool esc_swallowed;    // Esc cancelled a drag or resize: its release is dropped too
    struct {
        uint8_t hid;
        uint16_t window;
    } keys[HELD_KEYS];
    int key_count;
} gui_in;

void input_events_forget_windows(void)
{
    gui_in = (typeof(gui_in)){};
    first_press.armed = false;
    drag_reset();
    resize_reset();
}

static Target screen_target(const InputEvent *ev)
{
    return (Target){ SCREEN_WINDOW, GUI_PART_CLIENT, ev->x, ev->y };
}

static Target hit_target(const InputEvent *ev)
{
    GuiHit hit = gui_hit(ev->x, ev->y);
    return (Target){ hit.window, hit.part, hit.x, hit.y };
}

// The grab's window and part, the pointer relative to it (it may be outside
// it). False when the window is gone: the grab's events are then dropped.
static bool grab_target(const InputEvent *ev, Target *t)
{
    int ox, oy;
    if (gui_in.grab_lost || !gui_part_origin(gui_in.grab_window, gui_in.grab_part, &ox, &oy)) {
        if (!gui_in.grab_lost)
            fprintf(stderr, "comm: window %u went away during a mouse grab; its events are "
                            "dropped until every button is up\n", gui_in.grab_window);
        gui_in.grab_lost = true;
        return false;
    }
    *t = (Target){ gui_in.grab_window, gui_in.grab_part, (int16_t)(ev->x - ox),
                   (int16_t)(ev->y - oy) };
    return true;
}

// A key's window: the focus for a press (remembered), the press's window
// for a release. False for a release whose window is gone (dropped).
static bool key_window(const InputEvent *ev, uint16_t *window)
{
    if (ev->pressed) {
        *window = gui_focus();
        if (gui_in.key_count < HELD_KEYS)
            gui_in.keys[gui_in.key_count++] = (typeof(gui_in.keys[0])){ ev->hid, *window };
        else
            fprintf(stderr, "comm: %d keys held; key 0x%02X's release goes to the focus\n",
                    HELD_KEYS, ev->hid);
        return true;
    }
    *window = gui_focus();   // pressed before GUI mode, or past HELD_KEYS
    for (int i = 0; i < gui_in.key_count; i++) {
        if (gui_in.keys[i].hid != ev->hid)
            continue;
        *window = gui_in.keys[i].window;
        gui_in.keys[i] = gui_in.keys[--gui_in.key_count];
        int ox, oy;
        if (!gui_part_origin(*window, GUI_PART_CLIENT, &ox, &oy)) {
            fprintf(stderr, "comm: key 0x%02X released after its window %u went away; "
                            "dropped\n", ev->hid, *window);
            return false;
        }
        break;
    }
    return true;
}

static bool is_wheel(uint8_t button)
{
    return button == INPUT_BUTTON_WHEEL_UP || button == INPUT_BUTTON_WHEEL_DOWN;
}

// A button's window. Wheel notches: the window under the pointer, as it is.
// A press with no button held: the window under the pointer, raised and
// focused (gui_press), and the grab starts there; while a button is held,
// presses and releases go to the grab, which ends with the last release.
static bool button_target(const InputEvent *ev, Target *t)
{
    if (is_wheel(ev->button)) {
        *t = hit_target(ev);
        return true;
    }
    if (ev->pressed && !gui_in.grabbed) {
        // A left press in a client area near a framed edge may reach the
        // frame's zones (gui_edge_zone).
        GuiZone zone = {};
        GuiHit hit = gui_hit(ev->x, ev->y);
        bool near_edge = ev->button == INPUT_BUTTON_LEFT && gui_edge_zone(&hit, &zone);
        *t = (Target){ hit.window, hit.part, hit.x, hit.y };
        gui_press(t->window);
        gui_in.grabbed = true;
        gui_in.grab_lost = false;
        gui_in.grab_window = t->window;
        gui_in.grab_part = t->part;
        bool on_zone = near_edge
                       || (ev->button == INPUT_BUTTON_LEFT && t->part == GUI_PART_FRAME
                           && gui_frame_zone(t->window, t->x, t->y, &zone));
        gui_in.on_zone_button = on_zone && zone.action >= GUI_ZONE_BUTTON;
        gui_in.zone_button = zone;
        gui_in.on_move_zone = on_zone && zone.action == GUI_ZONE_MOVE;
        bool resize_zone = on_zone && zone.action >= GUI_ZONE_RESIZE_TOP
                           && zone.action <= GUI_ZONE_RESIZE_BOTTOM_RIGHT;
        gui_in.resize_zone = resize_zone ? zone.action : 0;
    }
    if (!gui_in.grabbed) {   // a release whose press came before GUI mode
        *t = hit_target(ev);
        return true;
    }
    bool ok = grab_target(ev, t);
    if (!ev->pressed && (ev->buttons & HELD_BUTTONS) == 0)
        gui_in.grabbed = false;
    return ok;
}

static bool motion_target(const InputEvent *ev, Target *t)
{
    if (!gui_active()) {
        *t = screen_target(ev);
        return motion_on;
    }
    if (gui_in.grabbed) {
        if (!grab_target(ev, t))
            return false;
    } else {
        *t = hit_target(ev);
    }
    return gui_wants_motion(t->window);
}

// Esc while the card drags or resizes cancels it; neither its press nor
// its release is sent.
static bool drag_key(const InputEvent *ev)
{
    if (ev->hid != KEY_ESCAPE)
        return false;
    if (ev->pressed && (drag_moving() || resize_active())) {
        drag_cancel();
        resize_cancel();
        gui_in.esc_swallowed = true;
        return true;
    }
    if (!ev->pressed && gui_in.esc_swallowed) {
        gui_in.esc_swallowed = false;
        return true;
    }
    return false;
}

static void send_key(const InputEvent *ev)
{
    if (gui_active() && drag_key(ev))
        return;
    uint16_t window = SCREEN_WINDOW;
    if (gui_active() && !key_window(ev, &window))
        return;
    uint8_t e[KEY_EVENT_MAX_SIZE];
    e[0] = EVENT_KEYBOARD;
    e[1] = event_flags(ev->pressed, ev->modifiers);
    put_u16(&e[2], window);
    e[4] = ev->hid;
    size_t len = 5 + put_utf8(&e[5], ev->ch);
    event_push(e, len);
}

// Frame button (type 8): window, button N, inside (1 at the press; at the
// release, whether the pointer is still in the zone, on the window's
// frame as it is now).
static void send_frame_button(const InputEvent *ev, const Target *t)
{
    bool inside = true;
    if (!ev->pressed) {
        GuiRect frame = gui_part_area(t->window, GUI_PART_FRAME);
        inside = gui_zone_contains(&gui_in.zone_button, frame.w, frame.h, t->x, t->y);
    }
    uint8_t e[EVENT_FRAME_BUTTON_SIZE];
    e[0] = EVENT_FRAME_BUTTON;
    e[1] = event_flags(ev->pressed, ev->modifiers);
    put_u16(&e[2], t->window);
    e[4] = (uint8_t)(gui_in.zone_button.action - GUI_ZONE_BUTTON);
    e[5] = inside;
    event_push(e, sizeof e);
}

// While a drag or a resize holds the mouse (gui_in.quiet): the left
// release ends it; no mouse events until every button is up.
static void drag_button(const InputEvent *ev)
{
    if (ev->button == INPUT_BUTTON_LEFT && !ev->pressed) {
        drag_release(ev->x, ev->y);
        resize_release(ev->x, ev->y);
    }
    if (!ev->pressed && !is_wheel(ev->button) && (ev->buttons & HELD_BUTTONS) == 0)
        gui_in.quiet = false;
}

static int distance(int a, int b)
{
    return a > b ? a - b : b - a;
}

// Whether this press at t (on a move zone or not) is the second of a
// double click; remembers it as a first press otherwise. Both presses must
// be of the same kind; a move zone's first press counts only if its drag
// didn't move the window (drag_moved: that drag is the last one, since
// any move-zone press in between would have been remembered instead).
static bool double_click(const InputEvent *ev, const Target *t, bool move_zone)
{
    if (!ev->pressed || is_wheel(ev->button))
        return false;
    uint32_t now = output_vsync_count();
    bool second = first_press.armed && first_press.move_zone == move_zone
                  && !(move_zone && drag_moved()) && first_press.button == ev->button
                  && first_press.window == t->window && first_press.part == t->part
                  && distance(first_press.x, ev->x) <= DOUBLE_CLICK_DISTANCE
                  && distance(first_press.y, ev->y) <= DOUBLE_CLICK_DISTANCE
                  && now - first_press.vsync <= DOUBLE_CLICK_VSYNCS;
    first_press = (typeof(first_press)){ !second, move_zone, ev->button, t->window, t->part,
                                         ev->x, ev->y, now };
    return second;
}

static void send_mouse_button(const InputEvent *ev, const Target *t, bool double_click)
{
    uint8_t e[BUTTON_EVENT_SIZE];
    e[0] = EVENT_MOUSE_BUTTON;
    e[1] = event_flags(ev->pressed, ev->modifiers);
    if (double_click)
        e[1] |= EVENT_FLAG_DOUBLE;
    put_u16(&e[2], t->window);
    e[4] = (uint8_t)t->part;
    e[5] = ev->button;
    put_u16(&e[6], (uint16_t)t->x);
    put_u16(&e[8], (uint16_t)t->y);
    event_push(e, sizeof e);
}

static void send_button(const InputEvent *ev)
{
    Target t = screen_target(ev);
    if (gui_active()) {
        bool ok = button_target(ev, &t);
        if (gui_in.quiet) {
            drag_button(ev);
            return;
        }
        if (gui_in.on_move_zone) {   // the press
            gui_in.on_move_zone = false;
            if (ok && double_click(ev, &t, true)) {
                // The second of a double click: sent, no drag; its
                // release and any motion go to the grab as usual.
                send_mouse_button(ev, &t, true);
                return;
            }
            gui_in.quiet = true;   // the card drags from here
            drag_start(t.window, ev->x, ev->y);
            return;
        }
        if (gui_in.resize_zone != 0) {   // the press: the card resizes from here
            uint8_t action = gui_in.resize_zone;
            gui_in.resize_zone = 0;
            gui_in.quiet = true;
            resize_start(t.window, action, ev->x, ev->y);
            return;
        }
        // A left press on a button zone, and its release, are frame-button
        // events; other buttons meanwhile go to the grab as usual.
        if (ev->button == INPUT_BUTTON_LEFT && gui_in.on_zone_button) {
            if (!ev->pressed)
                gui_in.on_zone_button = false;
            if (ok)
                send_frame_button(ev, &t);
            return;
        }
        if (!ok)
            return;
    }
    send_mouse_button(ev, &t, double_click(ev, &t, false));
}

static void send_motion(const InputEvent *ev)
{
    if (gui_active() && gui_in.quiet) {
        drag_pointer(ev->x, ev->y);   // nothing if Esc cancelled it
        resize_pointer(ev->x, ev->y);
        return;
    }
    Target t;
    if (!motion_target(ev, &t))
        return;
    uint8_t e[MOTION_EVENT_SIZE];
    e[0] = EVENT_MOUSE_MOTION;
    e[1] = event_flags(false, ev->modifiers);
    put_u16(&e[2], t.window);
    e[4] = (uint8_t)t.part;
    put_u16(&e[5], (uint16_t)t.x);
    put_u16(&e[7], (uint16_t)t.y);
    put_u16(&e[9], (uint16_t)ev->dx);
    put_u16(&e[11], (uint16_t)ev->dy);
    e[13] = ev->buttons;
    event_push(e, sizeof e);
}

void input_events_send(const InputEvent *ev)
{
    if (ev->type == INPUT_KEY)
        send_key(ev);
    else if (ev->type == INPUT_MOUSE_BUTTON)
        send_button(ev);
    else
        send_motion(ev);
}

static int16_t add_saturated(int16_t a, int16_t b)
{
    int sum = a + b;
    return (int16_t)(sum > INT16_MAX ? INT16_MAX : sum < INT16_MIN ? INT16_MIN : sum);
}

// Whether two motions go to the same window and part, so they can be
// merged: always outside GUI mode and during a grab.
static bool same_motion_target(const InputEvent *a, const InputEvent *b)
{
    if (!gui_active() || gui_in.grabbed)
        return true;
    GuiHit ha = gui_hit(a->x, a->y), hb = gui_hit(b->x, b->y);
    return ha.window == hb.window && ha.part == hb.part;
}

void input_events_forward(void)
{
    InputEvent ev;
    InputEvent motion;
    bool have_motion = false;
    while (input_next_event(&ev)) {
        if (ev.type == INPUT_MOUSE_MOTION) {
            if (have_motion && ev.modifiers == motion.modifiers
                && same_motion_target(&motion, &ev)) {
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
        input_events_send(&ev);
    }
    if (have_motion)
        send_motion(&motion);
}
