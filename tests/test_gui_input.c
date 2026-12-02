// Input in GUI mode (task 17.7) through the test emulator: hit-test, events
// tagged with window and part, a press raises and focuses (a popup's only
// raises), "focus changed", set focus (0x93), focus when the focused window
// goes, the implicit grab, the wheel, key releases to their press's window,
// per-window motion (create flag, 0x96), and 0x2E dropped in GUI mode.
#include "check.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"
#include "input/input.h"
#include "input/input_core.h"
#include "output/output.h"

#include <string.h>

enum { KEY_A = 0x04, KEY_B = 0x05, MAX_EVENTS = 64 };

static Framebuffer card;

static void send(const uint8_t *bytes, int len)
{
    CHECK(len > 0);
    if (len > 0)
        comm_test_transfer(bytes, nullptr, (size_t)len);
}

// Runs the card (it forwards input), then reads the event stream until it
// is idle; returns how many events were parsed (up to max).
static int events(FcEvent *out, int max)
{
    uint8_t idle[64], rx[64];
    memset(idle, 0xFF, sizeof idle);
    comm_test_transfer(idle, nullptr, 0);
    FcParser parser;
    fc_parser_init(&parser);
    int n = 0;
    bool more = true;
    while (more) {
        comm_test_transfer(idle, rx, sizeof rx);
        more = false;
        for (size_t i = 0; i < sizeof rx; i++) {
            FcEvent ev;
            more |= rx[i] != 0xFF;
            if (fc_parser_feed(&parser, rx[i], &ev) && n < max)
                out[n++] = ev;
        }
    }
    CHECK(parser.len == 0);
    return n;
}

static void flush(void)
{
    FcEvent ev[MAX_EVENTS];
    events(ev, MAX_EVENTS);
}

static const FcInsets FRAME = { .top = 20, .left = 3, .bottom = 3, .right = 3 };

static void create(uint16_t id, int x, int y, int w, int h, uint8_t bg, uint8_t flags,
                   FcInsets insets)
{
    uint8_t b[24];
    send(b, fc_create_window(b, sizeof b, &(FcWindow){
                                 .id = id, .x = (int16_t)x, .y = (int16_t)y, .w = (uint16_t)w,
                                 .h = (uint16_t)h, .background = bg, .flags = flags,
                                 .insets = insets }));
}

static void destroy(uint16_t id)
{
    uint8_t b[4];
    send(b, fc_destroy_window(b, sizeof b, id));
}

static void set_focus(uint16_t id)
{
    uint8_t b[4];
    send(b, fc_set_focus(b, sizeof b, id));
}

static void motion(uint16_t id, bool on)
{
    uint8_t b[4];
    send(b, fc_motion_events(b, sizeof b, id, on));
}

// GUI mode at 640x480 with a mouse and a keyboard, the root's Expose read.
// Window 1 at (100, 100) and window 2 at (200, 150) on top of it, both
// 200x150 with a 20 px title bar and 3 px borders; they overlap at
// (200..300, 150..250).
static void start(void)
{
    fb_free(&card);
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(input_start(&card));
    CHECK(comm_init(&card));
    input_mouse_connected(true);
    input_keyboard_connected(true);
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_GUI, FC_RESOLUTION_640X480));
    create(1, 100, 100, 200, 150, 1, 0, FRAME);
    create(2, 200, 150, 200, 150, 2, 0, FRAME);
    flush();
}

static void pointer_to(int x, int y, uint8_t buttons)
{
    input_mouse_report((int16_t)(x - card.pointer.x), (int16_t)(y - card.pointer.y), 0, buttons);
}

static void buttons(uint8_t held)
{
    input_mouse_report(0, 0, 0, held);
}

static bool is_button(const FcEvent *ev, uint16_t window, FcPart part, int button, bool pressed,
                      int x, int y)
{
    return ev->type == FC_EV_MOUSE_BUTTON && ev->window == window && ev->part == part
           && ev->mouse_button.button == button && ev->pressed == pressed
           && ev->mouse_button.x == x && ev->mouse_button.y == y;
}

static bool is_motion(const FcEvent *ev, uint16_t window, FcPart part, int x, int y)
{
    return ev->type == FC_EV_MOUSE_MOTION && ev->window == window && ev->part == part
           && ev->mouse_motion.x == x && ev->mouse_motion.y == y;
}

static bool is_focus(const FcEvent *ev, uint16_t window, uint16_t previous)
{
    return ev->type == FC_EV_FOCUS_CHANGED && ev->window == window
           && ev->focus_changed.previous == previous;
}

static bool is_key(const FcEvent *ev, uint16_t window, uint8_t hid, bool pressed)
{
    return ev->type == FC_EV_KEYBOARD && ev->window == window && ev->key.hid == hid
           && ev->pressed == pressed;
}

static int exposed_area(const FcEvent *ev, int n, uint16_t window, FcPart part)
{
    int area = 0;
    for (int i = 0; i < n; i++)
        if (ev[i].type == FC_EV_EXPOSE && ev[i].window == window && ev[i].part == part)
            area += ev[i].expose.w * ev[i].expose.h;
    return area;
}

static int count_type(const FcEvent *ev, int n, FcEventType type)
{
    int k = 0;
    for (int i = 0; i < n; i++)
        k += ev[i].type == type;
    return k;
}

static uint8_t pixel(int x, int y)
{
    return fb_get_pixel(&card, (int16_t)x, (int16_t)y);
}

static void test_builder_and_parser(void)
{
    uint8_t b[4];
    CHECK(fc_set_focus(b, sizeof b, 0x1234) == 3 && b[0] == 0x93 && b[1] == 0x34 && b[2] == 0x12);
    CHECK(fc_set_focus(b, 2, 1) == -1);

    const uint8_t bytes[] = { 9, 0, 0x34, 0x12, 0x07, 0x00 };
    FcParser p;
    fc_parser_init(&p);
    FcEvent ev;
    for (size_t i = 0; i + 1 < sizeof bytes; i++)
        CHECK(!fc_parser_feed(&p, bytes[i], &ev));
    CHECK(fc_parser_feed(&p, bytes[sizeof bytes - 1], &ev));
    CHECK(is_focus(&ev, 0x1234, 7));
}

// A press on a covered window: focus changed, then the Exposes of what the
// raise uncovers, then the button event in the part's coordinates.
static void test_press_raises_and_focuses(void)
{
    start();
    FcEvent ev[MAX_EVENTS];
    pointer_to(110, 130, 0);   // window 1's client area, outside window 2
    CHECK(events(ev, MAX_EVENTS) == 0);   // motion is off everywhere
    CHECK(pixel(250, 200) == 2);
    buttons(1 << INPUT_BUTTON_LEFT);
    int n = events(ev, MAX_EVENTS);
    CHECK(n >= 3);
    CHECK(is_focus(&ev[0], 1, 0));
    CHECK(exposed_area(ev, n, 1, FC_PART_CLIENT) == 97 * 97);   // the overlap, client part
    CHECK(exposed_area(ev, n, 1, FC_PART_FRAME) == 100 * 100 - 97 * 97);
    CHECK(exposed_area(ev, n, 2, FC_PART_CLIENT) == 0);
    CHECK(is_button(&ev[n - 1], 1, FC_PART_CLIENT, FC_BUTTON_LEFT, true, 7, 10));
    CHECK(pixel(250, 200) == 1);   // window 1 is on top now
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 1);
    CHECK(is_button(&ev[0], 1, FC_PART_CLIENT, FC_BUTTON_LEFT, false, 7, 10));

    // Again on the focused, topmost window: nothing but the button.
    buttons(1 << INPUT_BUTTON_RIGHT);
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 2);
    CHECK(is_button(&ev[0], 1, FC_PART_CLIENT, FC_BUTTON_RIGHT, true, 7, 10));

    // Window 2's title bar, now partly under window 1: frame coordinates.
    pointer_to(350, 160, 1 << INPUT_BUTTON_LEFT);
    n = events(ev, MAX_EVENTS);
    CHECK(is_focus(&ev[0], 2, 1));
    CHECK(exposed_area(ev, n, 2, FC_PART_CLIENT) + exposed_area(ev, n, 2, FC_PART_FRAME)
          == 100 * 100);
    CHECK(is_button(&ev[n - 1], 2, FC_PART_FRAME, FC_BUTTON_LEFT, true, 150, 10));
    buttons(0);
    flush();

    // The desktop: the root gets the focus, nothing is raised.
    pointer_to(500, 400, 1 << INPUT_BUTTON_MIDDLE);
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 3);
    CHECK(is_focus(&ev[0], 0, 2));
    CHECK(is_button(&ev[1], 0, FC_PART_CLIENT, FC_BUTTON_MIDDLE, true, 500, 400));
}

// A popup is raised among the popups, but the focus stays.
static void test_press_on_popup(void)
{
    start();
    set_focus(1);
    create(10, 150, 120, 80, 60, 10, FC_WINDOW_POPUP, (FcInsets){});
    create(11, 170, 140, 80, 60, 11, FC_WINDOW_POPUP, (FcInsets){});
    flush();
    pointer_to(155, 125, 1 << INPUT_BUTTON_LEFT);   // popup 10, outside popup 11
    buttons(0);
    FcEvent ev[MAX_EVENTS];
    int n = events(ev, MAX_EVENTS);
    CHECK(count_type(ev, n, FC_EV_FOCUS_CHANGED) == 0);
    CHECK(exposed_area(ev, n, 10, FC_PART_CLIENT) == 60 * 40);
    CHECK(is_button(&ev[n - 2], 10, FC_PART_CLIENT, FC_BUTTON_LEFT, true, 5, 5));
    CHECK(pixel(200, 160) == 10);
    // Keys still go to window 1.
    input_key(KEY_A, true);
    input_key(KEY_A, false);
    CHECK(events(ev, MAX_EVENTS) == 2);
    CHECK(is_key(&ev[0], 1, KEY_A, true) && is_key(&ev[1], 1, KEY_A, false));

    // A normal window raised stays below the popups.
    set_focus(2);
    flush();
    CHECK(pixel(200, 160) == 10);
    // Set focus can focus a popup.
    set_focus(11);
    n = events(ev, MAX_EVENTS);
    CHECK(is_focus(&ev[0], 11, 2));
    CHECK(pixel(200, 160) == 11);
}

static void test_set_focus(void)
{
    start();
    FcEvent ev[MAX_EVENTS];
    set_focus(1);
    int n = events(ev, MAX_EVENTS);
    CHECK(is_focus(&ev[0], 1, 0));
    CHECK(exposed_area(ev, n, 1, FC_PART_CLIENT) == 97 * 97);
    CHECK(count_type(ev, n, FC_EV_EXPOSE) + 1 == n);
    // Again: no event, nothing to raise.
    set_focus(1);
    CHECK(events(ev, MAX_EVENTS) == 0);
    // The focused window covered by a new one: set focus raises it, no
    // "focus changed".
    create(3, 250, 200, 100, 100, 3, 0, (FcInsets){});
    flush();
    set_focus(1);
    n = events(ev, MAX_EVENTS);
    CHECK(count_type(ev, n, FC_EV_FOCUS_CHANGED) == 0);
    CHECK(exposed_area(ev, n, 1, FC_PART_CLIENT) == 47 * 47);
    CHECK(pixel(260, 210) == 1);
    // The root: focused, never raised.
    set_focus(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_focus(&ev[0], 0, 1));
    // Unknown window, and outside GUI mode: dropped.
    set_focus(99);
    CHECK(events(ev, MAX_EVENTS) == 0);
    input_key(KEY_A, true);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_key(&ev[0], 0, KEY_A, true));
    input_key(KEY_A, false);
    flush();
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    set_focus(0);
    CHECK(events(ev, MAX_EVENTS) == 0);
}

// The focused window destroyed: the topmost normal window left gets the
// focus (popups skipped), else the root; reported before the Exposes.
static void test_focus_when_destroyed(void)
{
    start();
    create(10, 500, 20, 80, 60, 10, FC_WINDOW_POPUP, (FcInsets){});
    set_focus(2);
    flush();
    FcEvent ev[MAX_EVENTS];
    destroy(2);
    int n = events(ev, MAX_EVENTS);
    CHECK(n > 1 && is_focus(&ev[0], 1, 2));
    CHECK(count_type(ev, n, FC_EV_EXPOSE) == n - 1);
    destroy(10);   // not focused: no event about the focus
    n = events(ev, MAX_EVENTS);
    CHECK(count_type(ev, n, FC_EV_FOCUS_CHANGED) == 0);
    create(11, 500, 20, 80, 60, 11, FC_WINDOW_POPUP, (FcInsets){});
    flush();
    destroy(1);
    n = events(ev, MAX_EVENTS);
    CHECK(is_focus(&ev[0], 0, 1));
    // Entering GUI mode again: the root has it, with no event.
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_GUI, FC_RESOLUTION_640X480));
    flush();
    input_key(KEY_B, true);
    input_key(KEY_B, false);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 2 && is_key(&ev[0], 0, KEY_B, true));
}

// Keys go to the focus; a release to the window its press went to.
static void test_key_releases(void)
{
    start();
    set_focus(1);
    flush();
    FcEvent ev[MAX_EVENTS];
    input_key(KEY_A, true);
    set_focus(2);
    input_key(KEY_B, true);
    input_key(KEY_A, false);
    input_key(KEY_B, false);
    int n = events(ev, MAX_EVENTS);
    CHECK(is_key(&ev[0], 1, KEY_A, true));   // forwarded before set focus ran
    CHECK(is_focus(&ev[1], 2, 1));
    CHECK(is_key(&ev[n - 3], 2, KEY_B, true));
    CHECK(is_key(&ev[n - 2], 1, KEY_A, false));
    CHECK(is_key(&ev[n - 1], 2, KEY_B, false));

    // The press's window destroyed before the release: the release is dropped.
    input_key(KEY_A, true);
    destroy(2);
    flush();
    input_key(KEY_A, false);
    CHECK(events(ev, MAX_EVENTS) == 0);
}

// While a button is held, mouse events go where it was pressed, in that
// part's coordinates, even outside it; other buttons too, without raising.
static void test_implicit_grab(void)
{
    start();
    motion(1, true);
    motion(2, true);
    flush();
    FcEvent ev[MAX_EVENTS];
    pointer_to(110, 130, 0);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_motion(&ev[0], 1, FC_PART_CLIENT, 7, 10));
    buttons(1 << INPUT_BUTTON_LEFT);
    flush();
    pointer_to(50, 60, 1 << INPUT_BUTTON_LEFT);   // over the root
    CHECK(events(ev, MAX_EVENTS) == 1 && is_motion(&ev[0], 1, FC_PART_CLIENT, -53, -60));
    pointer_to(350, 280, 1 << INPUT_BUTTON_LEFT);   // over window 2
    CHECK(events(ev, MAX_EVENTS) == 1 && is_motion(&ev[0], 1, FC_PART_CLIENT, 247, 160));
    buttons(1 << INPUT_BUTTON_LEFT | 1 << INPUT_BUTTON_RIGHT);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_button(&ev[0], 1, FC_PART_CLIENT, FC_BUTTON_RIGHT, true, 247, 160));
    // The wheel goes to the window under the pointer, not raised.
    input_mouse_report(0, 0, 1, 1 << INPUT_BUTTON_LEFT | 1 << INPUT_BUTTON_RIGHT);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_button(&ev[0], 2, FC_PART_CLIENT, FC_BUTTON_WHEEL_UP, true, 147, 110));
    buttons(1 << INPUT_BUTTON_RIGHT);
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 2 && is_button(&ev[0], 1, FC_PART_CLIENT, FC_BUTTON_LEFT, false, 247, 160));
    CHECK(is_button(&ev[1], 1, FC_PART_CLIENT, FC_BUTTON_RIGHT, false, 247, 160));
    // The grab is over: window 2 is under the pointer.
    pointer_to(351, 280, 0);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_motion(&ev[0], 2, FC_PART_CLIENT, 148, 110));
    // The wheel never raises nor focuses.
    input_mouse_report(0, 0, -1, 0);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_button(&ev[0], 2, FC_PART_CLIENT, FC_BUTTON_WHEEL_DOWN, true, 148, 110));
    CHECK(pixel(250, 200) == 1);

    // The grab's window destroyed: its events are dropped until every
    // button is up, then the pointer's window gets them again.
    buttons(1 << INPUT_BUTTON_LEFT);   // raises window 2
    flush();
    destroy(2);
    flush();
    pointer_to(352, 280, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 0);
    pointer_to(110, 130, 0);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_motion(&ev[0], 1, FC_PART_CLIENT, 7, 10));
}

// Motion goes only to windows that asked: the create flag or 0x96 (the
// root too); an unknown window is dropped.
static void test_motion_per_window(void)
{
    start();
    create(3, 400, 300, 100, 100, 3, FC_WINDOW_MOTION, (FcInsets){});
    flush();
    FcEvent ev[MAX_EVENTS];
    pointer_to(410, 310, 0);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_motion(&ev[0], 3, FC_PART_CLIENT, 10, 10));
    pointer_to(110, 130, 0);   // window 1: off
    pointer_to(10, 30, 0);     // the root: off
    CHECK(events(ev, MAX_EVENTS) == 0);
    motion(0, true);
    motion(3, false);
    motion(77, true);
    flush();
    pointer_to(11, 30, 0);
    pointer_to(410, 311, 0);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_motion(&ev[0], 0, FC_PART_CLIENT, 11, 30));
    // In the frame: frame coordinates.
    motion(1, true);
    flush();
    pointer_to(150, 105, 0);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_motion(&ev[0], 1, FC_PART_FRAME, 50, 5));
}

// Scroll isn't window-aware yet: dropped in GUI mode.
static void test_scroll_dropped(void)
{
    start();
    uint8_t b[8];
    CHECK(pixel(250, 140) == 1 && pixel(250, 160) == 2);   // window 2's top edge is at 150
    send(b, fc_scroll(b, sizeof b, 0, 20, 5));
    CHECK(pixel(250, 140) == 1 && pixel(250, 160) == 2 && pixel(250, 470) == 0);
}

int main(void)
{
    test_builder_and_parser();
    test_press_raises_and_focuses();
    test_press_on_popup();
    test_set_focus();
    test_focus_when_destroyed();
    test_key_releases();
    test_implicit_grab();
    test_motion_per_window();
    test_scroll_dropped();
    fb_free(&card);
    return check_exit_code();
}
