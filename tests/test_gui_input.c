// Input in GUI mode (task 17.7) through the test emulator: hit-test, events
// tagged with window and part, a press raises and focuses (a popup's only
// raises), "focus changed", set focus (0x93), focus when the focused window
// goes, the implicit grab, the wheel, key releases to their press's window,
// per-window motion (create flag, 0x96), and 0x2E dropped in GUI mode.
// Frame zones (task 17.8): zone sets (0x97, 0x98), anchored corners, first
// match wins, frame-button events. Move by dragging (task 17.9). Resize by
// dragging (task 17.10). Double clicks (flags bit 5 on the second press).
#include "check.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/band.h"
#include "framebuffer/framebuffer.h"
#include "input/input.h"
#include "input/input_core.h"
#include "output/output.h"
#include "output_test.h"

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

// ---- Zones (task 17.8) ---------------------------------------------------------

static void define_zones(uint8_t set, const FcZone *zones, uint8_t count)
{
    uint8_t b[3 + 9 * 20];
    send(b, fc_define_zone_set(b, sizeof b, set, zones, count));
}

static void zone_set(uint16_t id, uint8_t set)
{
    uint8_t b[4];
    send(b, fc_window_zone_set(b, sizeof b, id, set));
}

static bool is_frame_button(const FcEvent *ev, uint16_t window, int button, bool pressed,
                            bool inside)
{
    return ev->type == FC_EV_FRAME_BUTTON && ev->window == window && ev->part == FC_PART_FRAME
           && ev->frame_button.button == button && ev->pressed == pressed
           && ev->frame_button.inside == inside;
}

// Set 0 for the 200x150 windows of start(): close (button 0) and maximize
// (button 1) at the title bar's right, the title bar up to them (move), the
// bottom-right corner (resize). Window 2's close button is at screen
// (380..397, 153..169), its maximize button at (360..378, 153..169).
static const FcZone TITLE_ZONES[] = {
    { -20, 3, -3, 19, FC_ZONE_BUTTON(0) },
    { -40, 3, -22, 19, FC_ZONE_BUTTON(1) },
    { 3, 3, -42, 19, FC_ZONE_MOVE },
    { -8, -8, 0, 0, FC_ZONE_RESIZE_BOTTOM_RIGHT },
};
enum { TITLE_ZONE_COUNT = sizeof TITLE_ZONES / sizeof TITLE_ZONES[0] };

static void start_with_zones(void)
{
    start();
    define_zones(0, TITLE_ZONES, TITLE_ZONE_COUNT);
    set_focus(2);
    flush();
}

// Press and release the left button at (x, y); returns the events.
static int click(int x, int y, FcEvent *ev)
{
    pointer_to(x, y, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    return events(ev, MAX_EVENTS);
}

static void test_zone_builders_and_parser(void)
{
    uint8_t b[32];
    const FcZone z = { -24, 4, -4, 24, FC_ZONE_BUTTON(3) };
    CHECK(fc_define_zone_set(b, sizeof b, 2, &z, 1) == 12);
    const uint8_t want[] = { 0x97, 2, 1, 0xE8, 0xFF, 4, 0, 0xFC, 0xFF, 24, 0, 0x83 };
    CHECK(memcmp(b, want, sizeof want) == 0);
    CHECK(fc_define_zone_set(b, 11, 2, &z, 1) == -1);
    CHECK(fc_define_zone_set(b, sizeof b, 2, nullptr, 0) == 3 && b[2] == 0);
    CHECK(fc_window_zone_set(b, sizeof b, 0x1234, FC_ZONE_SET_NONE) == 4);
    CHECK(b[0] == 0x98 && b[1] == 0x34 && b[2] == 0x12 && b[3] == 255);
    CHECK(fc_window_zone_set(b, 3, 1, 0) == -1);

    const uint8_t bytes[] = { 8, 0x10 | 1, 0x34, 0x12, 5, 1 };
    FcParser p;
    fc_parser_init(&p);
    FcEvent ev;
    for (size_t i = 0; i + 1 < sizeof bytes; i++)
        CHECK(!fc_parser_feed(&p, bytes[i], &ev));
    CHECK(fc_parser_feed(&p, bytes[sizeof bytes - 1], &ev));
    CHECK(is_frame_button(&ev, 0x1234, 5, true, true) && ev.modifiers == 1);
}

// A left press on a button zone: "frame button" pressed, then released
// with inside = 1, and no mouse-button events.
static void test_frame_button_click(void)
{
    start_with_zones();
    FcEvent ev[MAX_EVENTS];
    int n = click(385, 160, ev);
    CHECK(n == 2);
    CHECK(is_frame_button(&ev[0], 2, 0, true, true));
    CHECK(is_frame_button(&ev[1], 2, 0, false, true));
    n = click(365, 160, ev);
    CHECK(n == 2 && is_frame_button(&ev[0], 2, 1, true, true));
    CHECK(is_frame_button(&ev[1], 2, 1, false, true));
    // Corners anchored on their own: the zone's last pixel and just past it.
    CHECK(click(396, 168, ev) == 2 && is_frame_button(&ev[0], 2, 0, true, true));
    CHECK(click(397, 168, ev) == 2 && ev[0].type == FC_EV_MOUSE_BUTTON);
    // A press on window 1's button raises and focuses it first.
    n = click(285, 110, ev);
    CHECK(n >= 4);
    CHECK(is_focus(&ev[0], 1, 2));
    CHECK(is_frame_button(&ev[n - 2], 1, 0, true, true));
    CHECK(is_frame_button(&ev[n - 1], 1, 0, false, true));
    CHECK(count_type(ev, n, FC_EV_MOUSE_BUTTON) == 0);
}

// Sliding off a button before the release: inside = 0, even over another
// button. Motion and other buttons go to the frame meanwhile.
static void test_frame_button_slide_off(void)
{
    start_with_zones();
    motion(2, true);
    flush();
    FcEvent ev[MAX_EVENTS];
    pointer_to(385, 160, 1 << INPUT_BUTTON_LEFT);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 2 && is_motion(&ev[0], 2, FC_PART_FRAME, 185, 10));
    CHECK(is_frame_button(&ev[1], 2, 0, true, true));
    pointer_to(365, 160, 1 << INPUT_BUTTON_LEFT);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_motion(&ev[0], 2, FC_PART_FRAME, 165, 10));
    buttons(1 << INPUT_BUTTON_LEFT | 1 << INPUT_BUTTON_RIGHT);
    CHECK(events(ev, MAX_EVENTS) == 1
          && is_button(&ev[0], 2, FC_PART_FRAME, FC_BUTTON_RIGHT, true, 165, 10));
    buttons(1 << INPUT_BUTTON_RIGHT);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_frame_button(&ev[0], 2, 0, false, false));
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 1
          && is_button(&ev[0], 2, FC_PART_FRAME, FC_BUTTON_RIGHT, false, 165, 10));
    // Off and back on before the release: inside.
    pointer_to(385, 160, 1 << INPUT_BUTTON_LEFT);
    pointer_to(100, 400, 1 << INPUT_BUTTON_LEFT);
    pointer_to(386, 161, 1 << INPUT_BUTTON_LEFT);
    flush();
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_frame_button(&ev[0], 2, 0, false, true));
}

// Presses that aren't a left press on a zone are mouse events: right and
// middle presses, the frame outside every zone, and the client area, which
// wins over a zone covering it.
static void test_zones_left_button_only(void)
{
    start_with_zones();
    FcEvent ev[MAX_EVENTS];
    pointer_to(385, 160, 1 << INPUT_BUTTON_RIGHT);
    buttons(0);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 2 && is_button(&ev[0], 2, FC_PART_FRAME, FC_BUTTON_RIGHT, true, 185, 10));
    n = click(250, 160, ev);   // the move zone: a drag that went nowhere
    CHECK(n == 0);
    n = click(397, 298, ev);   // the resize corner (in the frame): a resize to its own size
    CHECK(n == 0);
    n = click(388, 288, ev);   // the client area, past the grab width
    CHECK(n == 2 && is_button(&ev[0], 2, FC_PART_CLIENT, FC_BUTTON_LEFT, true, 185, 118));
    n = click(201, 250, ev);   // left border: no zone
    CHECK(n == 2 && is_button(&ev[0], 2, FC_PART_FRAME, FC_BUTTON_LEFT, true, 1, 100));

    const FcZone everywhere = { 0, 0, 0, 0, FC_ZONE_BUTTON(9) };
    define_zones(0, &everywhere, 1);
    flush();
    n = click(300, 250, ev);
    CHECK(n == 2 && is_button(&ev[0], 2, FC_PART_CLIENT, FC_BUTTON_LEFT, true, 97, 80));
    n = click(201, 250, ev);
    CHECK(n == 2 && is_frame_button(&ev[0], 2, 9, true, true));
}

// The first zone that matches wins; a zone that resolves to nothing on a
// small window is skipped.
static void test_zone_order_and_empty(void)
{
    start();
    const FcZone zones[] = {
        { 40, 0, -40, 20, FC_ZONE_BUTTON(1) },   // empty on a window under 80 px wide
        { 0, 0, 0, 20, FC_ZONE_BUTTON(2) },
        { 50, 0, 60, 20, FC_ZONE_BUTTON(3) },    // never: button 1 or 2 is before it
    };
    define_zones(3, zones, 3);
    create(3, 400, 300, 60, 50, 3, 0, FRAME);
    zone_set(2, 3);
    zone_set(3, 3);
    set_focus(2);
    flush();
    FcEvent ev[MAX_EVENTS];
    int n = click(255, 160, ev);   // window 2 (200 wide): button 1
    CHECK(n == 2 && is_frame_button(&ev[0], 2, 1, true, true));
    n = click(220, 160, ev);       // left of it: button 2
    CHECK(n == 2 && is_frame_button(&ev[0], 2, 2, true, true));
    n = click(455, 310, ev);       // window 3 (60 wide): button 1 is empty
    CHECK(n >= 2 && is_frame_button(&ev[n - 2], 3, 2, true, true));
    CHECK(is_frame_button(&ev[n - 1], 3, 2, false, true));
}

// Zone sets: new windows use set 0, a window can use another or none;
// redefining a set applies at once; bad sets and windows are dropped.
static void test_zone_sets(void)
{
    start_with_zones();
    FcEvent ev[MAX_EVENTS];
    const FcZone other = { 0, 0, 0, 20, FC_ZONE_BUTTON(7) };
    define_zones(1, &other, 1);
    zone_set(2, 1);
    flush();
    CHECK(click(385, 160, ev) == 2 && is_frame_button(&ev[0], 2, 7, true, true));
    zone_set(2, FC_ZONE_SET_NONE);
    flush();
    CHECK(click(385, 160, ev) == 2 && ev[0].type == FC_EV_MOUSE_BUTTON);
    zone_set(2, 0);
    flush();
    CHECK(click(385, 160, ev) == 2 && is_frame_button(&ev[0], 2, 0, true, true));
    define_zones(0, &other, 1);   // every window on set 0 follows
    flush();
    CHECK(click(385, 160, ev) == 2 && is_frame_button(&ev[0], 2, 7, true, true));
    define_zones(0, nullptr, 0);  // an empty set
    flush();
    CHECK(click(385, 160, ev) == 2 && ev[0].type == FC_EV_MOUSE_BUTTON);

    // Dropped: set 8, more than 16 zones, a reserved action. Set 0 stays.
    define_zones(0, TITLE_ZONES, TITLE_ZONE_COUNT);
    define_zones(8, &other, 1);
    FcZone many[17];
    for (int i = 0; i < 17; i++)
        many[i] = other;
    define_zones(0, many, 17);
    const FcZone reserved[] = { other, { 0, 0, 0, 0, 10 } };
    define_zones(0, reserved, 2);
    const FcZone zero_action = { 0, 0, 0, 0, 0 };
    define_zones(0, &zero_action, 1);
    flush();
    CHECK(click(385, 160, ev) == 2 && is_frame_button(&ev[0], 2, 0, true, true));
    // After a set too large, the next command still runs: its bytes were read.
    uint8_t b[4];
    send(b, fc_echo(b, sizeof b, 0x5A));
    CHECK(events(ev, MAX_EVENTS) == 1 && ev[0].type == FC_EV_ECHO && ev[0].echo == 0x5A);

    // Window zone set dropped for the root, a popup, an unknown window or set.
    create(4, 50, 300, 100, 50, 4, FC_WINDOW_POPUP, (FcInsets){});
    zone_set(0, 0);
    zone_set(4, 0);
    zone_set(77, 0);
    zone_set(2, 8);
    flush();
    CHECK(click(385, 160, ev) == 2 && is_frame_button(&ev[0], 2, 0, true, true));

    // A window with no frame has no zones; nor a popup.
    uint8_t ins[16];
    send(ins, fc_set_insets(ins, sizeof ins, 2, (FcInsets){}));
    flush();
    CHECK(click(385, 160, ev) == 2 && is_button(&ev[0], 2, FC_PART_CLIENT, FC_BUTTON_LEFT, true,
                                                185, 10));
}

// Entering GUI mode empties every set; outside it the commands are dropped.
static void test_zone_sets_cleared(void)
{
    start_with_zones();
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    define_zones(0, TITLE_ZONES, TITLE_ZONE_COUNT);
    zone_set(2, 0);
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_GUI, FC_RESOLUTION_640X480));
    create(2, 200, 150, 200, 150, 2, 0, FRAME);
    flush();
    FcEvent ev[MAX_EVENTS];
    int n = click(385, 160, ev);
    CHECK(n >= 2 && ev[n - 2].type == FC_EV_MOUSE_BUTTON);
}

// The button's window changes while it is held: the release is checked
// on the window as it is (resized: the zone moved with its right edge);
// destroyed: the release is dropped.
static void test_frame_button_window_changes(void)
{
    start_with_zones();
    FcEvent ev[MAX_EVENTS];
    pointer_to(385, 160, 1 << INPUT_BUTTON_LEFT);
    flush();
    uint8_t b[16];
    send(b, fc_configure_window(b, sizeof b, 2, 200, 150, 220, 150));   // button 0 at 400..417
    flush();
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 1 && is_frame_button(&ev[0], 2, 0, false, false));
    pointer_to(405, 160, 1 << INPUT_BUTTON_LEFT);
    flush();
    destroy(2);
    flush();
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 0);
    // Then presses work again.
    CHECK(click(285, 110, ev) >= 2);
}

// ---- Move by dragging (task 17.9) ---------------------------------------------

enum { KEY_ESCAPE = 0x29 };

static bool is_configured(const FcEvent *ev, uint16_t window, int x, int y, int w, int h)
{
    return ev->type == FC_EV_CONFIGURED && ev->window == window && ev->configured.x == x
           && ev->configured.y == y && ev->configured.w == w && ev->configured.h == h;
}

// Window 2 (start(): at 200,150, color 2) is where its top-left pixel is
// and window 1 (color 1) shows just left of it.
static bool window2_at(int x, int y)
{
    return pixel(x, y) == 2 && pixel(x + 199, y + 149) == 2 && pixel(x - 1, y + 10) != 2;
}

// The pointer to (x, y), its events read, then a left press there.
static void press_at(int x, int y)
{
    pointer_to(x, y, 0);
    flush();
    buttons(1 << INPUT_BUTTON_LEFT);
}

// A left press on the title bar's move zone (window 2, grabbed 50,10 from
// its corner), with motion events on, so any that leaks out shows. The
// card runs it: nothing is sent; the first move waits for a VSync.
static void press_title(void)
{
    start_with_zones();
    motion(2, true);
    motion(0, true);
    flush();
    press_at(250, 160);
    FcEvent ev[MAX_EVENTS];
    CHECK(events(ev, MAX_EVENTS) == 0);
}

// The window follows the pointer at most once per VSync, copying its
// pixels; no mouse events; "configured" at the release, before the last
// move's Exposes.
static void test_drag_moves(void)
{
    press_title();
    FcEvent ev[MAX_EVENTS];
    pointer_to(270, 190, 1 << INPUT_BUTTON_LEFT);
    CHECK(events(ev, MAX_EVENTS) == 0);
    CHECK(window2_at(200, 150));   // no VSync yet
    output_frame();
    int n = events(ev, MAX_EVENTS);
    CHECK(window2_at(220, 180));
    CHECK(exposed_area(ev, n, 2, FC_PART_CLIENT) == 0);   // copied, not exposed
    CHECK(exposed_area(ev, n, 2, FC_PART_FRAME) == 0);
    CHECK(exposed_area(ev, n, 1, FC_PART_CLIENT) > 0);    // what it uncovered
    CHECK(count_type(ev, n, FC_EV_EXPOSE) == n);
    pointer_to(280, 200, 1 << INPUT_BUTTON_LEFT);         // same VSync: waits
    CHECK(events(ev, MAX_EVENTS) == 0 && window2_at(220, 180));
    output_frame();
    flush();
    CHECK(window2_at(230, 190));
    pointer_to(300, 210, 1 << INPUT_BUTTON_LEFT);
    buttons(0);   // the release moves it at once
    n = events(ev, MAX_EVENTS);
    CHECK(n >= 2 && is_configured(&ev[0], 2, 250, 200, 200, 150));
    CHECK(count_type(ev, n, FC_EV_EXPOSE) == n - 1);
    CHECK(window2_at(250, 200));
    // The mouse is the host's again.
    pointer_to(300, 300, 0);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_motion(&ev[0], 2, FC_PART_CLIENT, 47, 80));
}

// A press that ends where it started sends nothing; moving away and back
// too. A drag raises and focuses its window first.
static void test_drag_nowhere(void)
{
    press_title();
    FcEvent ev[MAX_EVENTS];
    pointer_to(300, 300, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    flush();
    CHECK(window2_at(250, 290));
    pointer_to(250, 160, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    int n = events(ev, MAX_EVENTS);
    CHECK(count_type(ev, n, FC_EV_CONFIGURED) == 0);
    CHECK(count_type(ev, n, FC_EV_MOUSE_BUTTON) == 0 && window2_at(200, 150));

    press_at(150, 110);   // window 1's title bar
    n = events(ev, MAX_EVENTS);
    CHECK(n >= 1 && is_focus(&ev[0], 1, 2));
    CHECK(count_type(ev, n, FC_EV_MOUSE_BUTTON) == 0);
    pointer_to(140, 100, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n >= 1 && is_configured(&ev[0], 1, 90, 90, 200, 150));
    CHECK(count_type(ev, n, FC_EV_CONFIGURED) == 1 && count_type(ev, n, FC_EV_EXPOSE) == n - 1);
}

// Esc cancels: the window goes back, no event (neither Esc's press nor its
// release); the mouse stays quiet until the left release, which sends
// nothing. Then Esc is an ordinary key again.
static void test_drag_cancel(void)
{
    press_title();
    FcEvent ev[MAX_EVENTS];
    pointer_to(300, 250, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    flush();
    CHECK(window2_at(250, 240));
    input_key(KEY_ESCAPE, true);
    int n = events(ev, MAX_EVENTS);
    CHECK(window2_at(200, 150));
    CHECK(count_type(ev, n, FC_EV_EXPOSE) == n);
    input_key(KEY_ESCAPE, false);
    pointer_to(320, 260, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    CHECK(events(ev, MAX_EVENTS) == 0 && window2_at(200, 150));
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 0);
    input_key(KEY_ESCAPE, true);
    input_key(KEY_ESCAPE, false);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 2 && is_key(&ev[0], 2, KEY_ESCAPE, true) && is_key(&ev[1], 2, KEY_ESCAPE, false));
    // Other keys go to the focus during a drag.
    press_at(250, 160);
    input_key(KEY_A, true);
    input_key(KEY_A, false);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 2 && is_key(&ev[0], 2, KEY_A, true));
    buttons(0);
    flush();
}

// Other buttons and the wheel during a drag send nothing, nor do their
// releases after the left one; the drag ends at the left release.
static void test_drag_other_buttons(void)
{
    press_title();
    FcEvent ev[MAX_EVENTS];
    buttons(1 << INPUT_BUTTON_LEFT | 1 << INPUT_BUTTON_RIGHT);
    input_mouse_report(0, 0, 1, 1 << INPUT_BUTTON_LEFT | 1 << INPUT_BUTTON_RIGHT);
    pointer_to(260, 170, 1 << INPUT_BUTTON_LEFT | 1 << INPUT_BUTTON_RIGHT);
    buttons(1 << INPUT_BUTTON_RIGHT);   // the left release: moved, configured
    int n = events(ev, MAX_EVENTS);
    CHECK(n >= 1 && is_configured(&ev[0], 2, 210, 160, 200, 150));
    CHECK(count_type(ev, n, FC_EV_MOUSE_BUTTON) == 0 && count_type(ev, n, FC_EV_MOUSE_MOTION) == 0);
    pointer_to(270, 180, 1 << INPUT_BUTTON_RIGHT);
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 0 && window2_at(210, 160));
    n = click(300, 300, ev);   // then the mouse works as usual
    CHECK(n == 3 && is_button(&ev[1], 2, FC_PART_CLIENT, FC_BUTTON_LEFT, true, 87, 120));
}

// The pointer stays on the screen, the window needn't: dragged to the
// top-left corner it goes to negative coordinates (the grabbed point
// shows). The host destroying the window ends the drag quietly; the host
// moving it meanwhile: the drag goes on from the pointer.
static void test_drag_edges_and_host(void)
{
    press_title();
    FcEvent ev[MAX_EVENTS];
    pointer_to(0, 0, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    int n = events(ev, MAX_EVENTS);
    CHECK(n >= 1 && is_configured(&ev[0], 2, -50, -10, 200, 150));
    CHECK(pixel(0, 0) == 2 && pixel(149, 139) == 2);

    press_at(10, 5);   // grabbed 60,15 from its corner
    flush();
    uint8_t b[16];
    send(b, fc_configure_window(b, sizeof b, 2, 300, 300, 100, 100));
    flush();
    pointer_to(70, 25, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n >= 1 && is_configured(&ev[0], 2, 10, 10, 100, 100));

    press_at(80, 20);
    flush();
    destroy(2);
    flush();
    pointer_to(200, 200, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 0);
    press_at(150, 110);   // window 1's title bar: drags work again
    pointer_to(160, 120, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n >= 1 && is_configured(&ev[0], 1, 110, 110, 200, 150));
}

// On a card whose video sends rows one by one, a move waits until the
// video is below the rows it touches (old and new rectangles), once per
// VSync; when they reach the screen's bottom, for the blanking. The release
// moves at once.
static void test_drag_follows_the_beam(void)
{
    press_title();
    FcEvent ev[MAX_EVENTS];
    output_test_set_scan_row(100);
    pointer_to(270, 190, 1 << INPUT_BUTTON_LEFT);   // to 220,180: rows 150..329
    output_frame();
    flush();
    CHECK(window2_at(200, 150));
    output_test_set_scan_row(329);
    flush();
    CHECK(window2_at(200, 150));
    output_test_set_scan_row(OUTPUT_SCAN_BLANKING);   // the band doesn't reach the bottom
    flush();
    CHECK(window2_at(200, 150));
    output_test_set_scan_row(330);
    int n = events(ev, MAX_EVENTS);
    CHECK(window2_at(220, 180) && exposed_area(ev, n, 1, FC_PART_CLIENT) > 0);
    pointer_to(280, 200, 1 << INPUT_BUTTON_LEFT);   // same VSync: waits
    output_test_set_scan_row(470);
    flush();
    CHECK(window2_at(220, 180));

    // Down to 290,340 + 10: rows 180..489, past the bottom: the blanking.
    pointer_to(340, 350, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    output_test_set_scan_row(479);
    flush();
    CHECK(window2_at(220, 180));
    output_test_set_scan_row(OUTPUT_SCAN_BLANKING);
    flush();
    CHECK(pixel(290, 340) == 2 && pixel(289, 350) != 2 && pixel(489, 479) == 2);

    output_test_set_scan_row(0);   // the release doesn't wait
    pointer_to(300, 300, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n >= 1 && is_configured(&ev[0], 2, 250, 290, 200, 150) && window2_at(250, 290));
    output_test_set_scan_row(OUTPUT_NO_BEAM);
}

// A mode switch in the middle of a drag ends it: the mouse is the host's
// in graphics mode at once (the switch put the pointer in the middle).
static void test_drag_mode_switch(void)
{
    press_title();
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    flush();
    FcEvent ev[MAX_EVENTS];
    buttons(0);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_button(&ev[0], 0, FC_PART_CLIENT, FC_BUTTON_LEFT, false, 320, 240));
}

// ---- Resize by dragging (task 17.10) -------------------------------------------

static bool is_resize(const FcEvent *ev, uint16_t window, int x, int y, int w, int h)
{
    return ev->type == FC_EV_RESIZE_REQUESTED && ev->window == window
           && ev->resize_requested.x == x && ev->resize_requested.y == y
           && ev->resize_requested.w == w && ev->resize_requested.h == h;
}

// The band as the video shows it: on, around x, y, w, h.
static bool band_at(int x, int y, int w, int h)
{
    FbBandFrame b = fb_band_frame(&card);
    return b.on && b.rect.left == x && b.rect.top == y && b.rect.right == x + w
           && b.rect.bottom == y + h;
}

static bool band_off(void)
{
    return !fb_band_frame(&card).on;
}

// A left press on window 2's bottom-right corner (start_with_zones), with
// motion events on, so any that leaks out shows. Nothing is sent; the band
// shows around the window.
static void press_corner(void)
{
    start_with_zones();
    motion(2, true);
    motion(0, true);
    flush();
    press_at(397, 298);
    FcEvent ev[MAX_EVENTS];
    CHECK(events(ev, MAX_EVENTS) == 0);
    CHECK(band_at(200, 150, 200, 150));
}

// The band follows the pointer; the window doesn't change and no mouse
// event goes out; at the release, "resize requested" with the band, which
// goes. Then the mouse is the host's again.
static void test_resize_corner(void)
{
    press_corner();
    FcEvent ev[MAX_EVENTS];
    pointer_to(427, 318, 1 << INPUT_BUTTON_LEFT);
    CHECK(events(ev, MAX_EVENTS) == 0);
    CHECK(band_at(200, 150, 230, 170));
    CHECK(window2_at(200, 150));
    output_frame();
    pointer_to(437, 328, 1 << INPUT_BUTTON_LEFT);
    CHECK(events(ev, MAX_EVENTS) == 0 && band_at(200, 150, 240, 180));
    buttons(0);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_resize(&ev[0], 2, 200, 150, 240, 180));
    CHECK(band_off() && window2_at(200, 150));
    pointer_to(300, 290, 0);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_motion(&ev[0], 2, FC_PART_CLIENT, 97, 120));
}

// Each resize zone drags its edges: a zone over the whole frame, a press
// on the left border, the pointer 10 right and 20 down.
static void test_resize_edges(void)
{
    static const struct {
        uint8_t action;
        int x, y, w, h;
    } cases[] = {
        { FC_ZONE_RESIZE_TOP, 200, 170, 200, 130 },
        { FC_ZONE_RESIZE_BOTTOM, 200, 150, 200, 170 },
        { FC_ZONE_RESIZE_LEFT, 210, 150, 190, 150 },
        { FC_ZONE_RESIZE_RIGHT, 200, 150, 210, 150 },
        { FC_ZONE_RESIZE_TOP_LEFT, 210, 170, 190, 130 },
        { FC_ZONE_RESIZE_TOP_RIGHT, 200, 170, 210, 130 },
        { FC_ZONE_RESIZE_BOTTOM_LEFT, 210, 150, 190, 170 },
        { FC_ZONE_RESIZE_BOTTOM_RIGHT, 200, 150, 210, 170 },
    };
    start_with_zones();
    FcEvent ev[MAX_EVENTS];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const FcZone zone = { 0, 0, 0, 0, cases[i].action };
        define_zones(0, &zone, 1);
        press_at(201, 250);
        pointer_to(211, 270, 1 << INPUT_BUTTON_LEFT);
        buttons(0);
        int n = events(ev, MAX_EVENTS);
        CHECK(n == 1 && is_resize(&ev[0], 2, cases[i].x, cases[i].y, cases[i].w, cases[i].h));
        CHECK(band_off());
    }
}

// The band never gets smaller than the insets (20 + 3 high, 3 + 3 wide)
// plus one client pixel; the edges not dragged stay.
static void test_resize_minimum(void)
{
    press_corner();
    FcEvent ev[MAX_EVENTS];
    pointer_to(0, 0, 1 << INPUT_BUTTON_LEFT);
    flush();
    CHECK(band_at(200, 150, 7, 24));
    buttons(0);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_resize(&ev[0], 2, 200, 150, 7, 24));

    const FcZone zone = { 0, 0, 0, 0, FC_ZONE_RESIZE_TOP_LEFT };
    define_zones(0, &zone, 1);
    press_at(201, 250);
    pointer_to(639, 479, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_resize(&ev[0], 2, 393, 276, 7, 24));
}

// A release on the window's own rectangle sends nothing: a click on the
// corner, or a drag that came back.
static void test_resize_nowhere(void)
{
    press_corner();
    FcEvent ev[MAX_EVENTS];
    pointer_to(500, 400, 1 << INPUT_BUTTON_LEFT);
    flush();
    CHECK(band_at(200, 150, 303, 252));
    pointer_to(397, 298, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 0 && band_off());
}

// Esc cancels: the band goes, no event (neither Esc's press nor its
// release); the mouse stays quiet until the left release, which sends
// nothing. Then Esc is an ordinary key again.
static void test_resize_cancel(void)
{
    press_corner();
    FcEvent ev[MAX_EVENTS];
    pointer_to(450, 350, 1 << INPUT_BUTTON_LEFT);
    flush();
    input_key(KEY_ESCAPE, true);
    CHECK(events(ev, MAX_EVENTS) == 0 && band_off());
    input_key(KEY_ESCAPE, false);
    pointer_to(460, 360, 1 << INPUT_BUTTON_LEFT);
    CHECK(events(ev, MAX_EVENTS) == 0 && band_off());
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 0 && window2_at(200, 150));
    input_key(KEY_ESCAPE, true);
    input_key(KEY_ESCAPE, false);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 2 && is_key(&ev[0], 2, KEY_ESCAPE, true) && is_key(&ev[1], 2, KEY_ESCAPE, false));
}

// The host moving the window during a resize: the dragged edges follow the
// pointer from where they were, the others are the window's now. The host
// destroying it ends the resize quietly (the band goes); then resizes work
// again.
static void test_resize_host_changes(void)
{
    press_corner();
    FcEvent ev[MAX_EVENTS];
    uint8_t b[16];
    send(b, fc_configure_window(b, sizeof b, 2, 300, 200, 100, 100));
    flush();
    pointer_to(417, 318, 1 << INPUT_BUTTON_LEFT);   // right 400 + 20, bottom 300 + 20
    flush();
    CHECK(band_at(300, 200, 120, 120));
    buttons(0);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_resize(&ev[0], 2, 300, 200, 120, 120));

    press_at(397, 297);   // the corner of window 2 as it is now (300,200 100x100)
    flush();
    CHECK(band_at(300, 200, 100, 100));
    destroy(2);
    flush();
    CHECK(band_off());
    pointer_to(420, 320, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    CHECK(events(ev, MAX_EVENTS) == 0);
    press_at(297, 247);   // window 1's corner (100,100 200x150)
    pointer_to(307, 257, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n >= 1 && is_resize(&ev[n - 1], 1, 100, 100, 210, 160));
}

// A mode switch in the middle of a resize ends it: the band goes and the
// mouse is the host's in graphics mode at once.
static void test_resize_mode_switch(void)
{
    press_corner();
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    flush();
    CHECK(band_off());
    FcEvent ev[MAX_EVENTS];
    buttons(0);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_button(&ev[0], 0, FC_PART_CLIENT, FC_BUTTON_LEFT, false, 320, 240));
}

// The grab width inside (FORTUNA_GUI_GRAB_INSIDE, 5 px): a left press in
// the client area within 5 px of a framed edge reaches the zone on the
// frame pixel just beyond it (a corner first, then either edge); with no
// zone there, or further in, it is an ordinary client press. Outside the
// window nothing grabs it. Window 2's client area: 203..396 x 170..296
// (194 x 127).
static void test_resize_grab_inside(void)
{
    static_assert(FORTUNA_GUI_GRAB_INSIDE == 5, "the points below assume 5 px");
    start_with_zones();
    FcEvent ev[MAX_EVENTS];
    press_at(394, 294);   // client (191, 124): to frame (197, 147), the corner zone
    CHECK(events(ev, MAX_EVENTS) == 0 && band_at(200, 150, 200, 150));
    pointer_to(404, 304, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_resize(&ev[0], 2, 200, 150, 210, 160));

    n = click(391, 291, ev);   // client (188, 121): 6 px from the edges, the app's
    CHECK(n == 2 && is_button(&ev[0], 2, FC_PART_CLIENT, FC_BUTTON_LEFT, true, 188, 121));
    n = click(395, 250, ev);   // near the right edge, but no zone on that border
    CHECK(n == 2 && is_button(&ev[0], 2, FC_PART_CLIENT, FC_BUTTON_LEFT, true, 192, 80));
    pointer_to(394, 294, 1 << INPUT_BUTTON_RIGHT);   // other buttons: the app's
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 2 && is_button(&ev[0], 2, FC_PART_CLIENT, FC_BUTTON_RIGHT, true, 191, 124));
    n = click(402, 302, ev);   // just outside the window: the root's
    CHECK(n == 3 && is_focus(&ev[0], 0, 2)
          && is_button(&ev[1], 0, FC_PART_CLIENT, FC_BUTTON_LEFT, true, 402, 302));

    // A zone on one edge alone: the right border resizes, here 2 px inside
    // the client area near the bottom-right corner, which the corner zone
    // also reaches (it comes first).
    const FcZone right = { -3, 0, 0, 0, FC_ZONE_RESIZE_RIGHT };
    define_zones(0, &right, 1);
    press_at(394, 294);
    pointer_to(404, 294, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n >= 1 && is_resize(&ev[n - 1], 2, 200, 150, 210, 150));
}

// The event's bytes (type 7), parsed by the client library.
static void test_resize_parser(void)
{
    const uint8_t bytes[] = { 7, 0, 0x02, 0x00, 0xF6, 0xFF, 0x14, 0x00, 0x40, 0x01, 0xF0, 0x00 };
    FcParser p;
    fc_parser_init(&p);
    FcEvent ev;
    for (size_t i = 0; i + 1 < sizeof bytes; i++)
        CHECK(!fc_parser_feed(&p, bytes[i], &ev));
    CHECK(fc_parser_feed(&p, bytes[sizeof bytes - 1], &ev));
    CHECK(is_resize(&ev, 2, -10, 20, 320, 240));
}

// ---- Double click -------------------------------------------------------------

static void wait_vsyncs(int n)
{
    for (int i = 0; i < n; i++)
        output_frame();
}

// Moves to (x, y), presses and releases a button (bit), then reads the
// events: the press's double-click mark, or -1 when the press or its
// release didn't come as expected (or the release was marked).
static int click_at(int x, int y, int button)
{
    pointer_to(x, y, 0);
    buttons((uint8_t)(1 << button));
    buttons(0);
    FcEvent ev[MAX_EVENTS];
    int n = events(ev, MAX_EVENTS);
    const FcEvent *press = nullptr, *release = nullptr;
    for (int i = 0; i < n; i++)
        if (ev[i].type == FC_EV_MOUSE_BUTTON && ev[i].mouse_button.button == button)
            *(ev[i].pressed ? &press : &release) = &ev[i];
    if (press == nullptr || release == nullptr || release->mouse_button.double_click)
        return -1;
    return press->mouse_button.double_click;
}

static void test_double_click_parser(void)
{
    const uint8_t bytes[] = { 1, 0x31, 0x02, 0x00, 0, 0, 5, 0, 6, 0 };
    FcParser p;
    fc_parser_init(&p);
    FcEvent ev = {};
    for (size_t i = 0; i < sizeof bytes; i++)
        fc_parser_feed(&p, bytes[i], &ev);
    CHECK(is_button(&ev, 2, FC_PART_CLIENT, 0, true, 5, 6));
    CHECK(ev.mouse_button.double_click && ev.modifiers == 1);
}

// Two quick presses in place: the second is marked; a third starts over,
// so a fourth is marked again. Releases never are.
static void test_double_click(void)
{
    start();
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 0);
    wait_vsyncs(5);
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 1);
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 0);
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 1);
    CHECK(click_at(150, 170, INPUT_BUTTON_RIGHT) == 0);
    CHECK(click_at(150, 170, INPUT_BUTTON_RIGHT) == 1);
    CHECK(click_at(150, 170, INPUT_BUTTON_MIDDLE) == 0);
    CHECK(click_at(150, 170, INPUT_BUTTON_MIDDLE) == 1);
}

// 400 ms = 24 VSyncs at most between the presses.
static void test_double_click_time(void)
{
    start();
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 0);
    wait_vsyncs(24);
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 1);
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 0);
    wait_vsyncs(25);
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 0);   // too slow: a first again
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 1);
}

// At most 4 px apart each way.
static void test_double_click_distance(void)
{
    start();
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 0);
    CHECK(click_at(154, 166, INPUT_BUTTON_LEFT) == 1);
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 0);
    CHECK(click_at(155, 170, INPUT_BUTTON_LEFT) == 0);
    CHECK(click_at(155, 175, INPUT_BUTTON_LEFT) == 0);
}

// The same button, window and part; the wheel is never marked.
static void test_double_click_same_target(void)
{
    start();
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 0);
    CHECK(click_at(150, 170, INPUT_BUTTON_RIGHT) == 0);
    CHECK(click_at(150, 170, INPUT_BUTTON_LEFT) == 0);   // the right press came between
    // Window 1's left border (frame, x 100-102), then its client area (x 103).
    CHECK(click_at(101, 170, INPUT_BUTTON_RIGHT) == 0);
    CHECK(click_at(104, 170, INPUT_BUTTON_RIGHT) == 0);
    // Window 1 (raised by these clicks): its client area's right edge
    // (x 296), then window 2's client area right of window 1 (x 300).
    CHECK(click_at(296, 240, INPUT_BUTTON_RIGHT) == 0);
    CHECK(click_at(300, 240, INPUT_BUTTON_RIGHT) == 0);

    FcEvent ev[MAX_EVENTS];
    pointer_to(150, 170, 0);
    events(ev, MAX_EVENTS);
    for (int i = 0; i < 2; i++)
        input_mouse_report(0, 0, 1, 0);   // a wheel notch up
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 2 && !ev[0].mouse_button.double_click && !ev[1].mouse_button.double_click);
}

// Graphics mode: window 0, the screen.
static void test_double_click_graphics_mode(void)
{
    start();
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    flush();
    CHECK(click_at(10, 10, INPUT_BUTTON_LEFT) == 0);
    CHECK(click_at(10, 10, INPUT_BUTTON_LEFT) == 1);
}

// ---- Double click on a move zone (protocol version 6) ----------------------------

// Clicks the left button at (x, y), returns the mouse-button events.
static int buttons_after_click(int x, int y, FcEvent *ev)
{
    FcEvent all[MAX_EVENTS];
    int n = click(x, y, all), m = 0;
    for (int i = 0; i < n; i++)
        if (all[i].type == FC_EV_MOUSE_BUTTON)
            ev[m++] = all[i];
    return m;
}

// The first click on the title bar drags (nothing sent); the second, in
// time and place, is sent on the frame part, marked, in frame coordinates,
// with its release, and the window stays; motion while it is held is
// motion, not a drag. A third press drags again.
static void test_move_zone_double_click(void)
{
    start_with_zones();
    FcEvent ev[MAX_EVENTS];
    CHECK(buttons_after_click(250, 160, ev) == 0);
    wait_vsyncs(5);
    motion(2, true);
    flush();
    press_at(252, 161);
    int n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_button(&ev[0], 2, FC_PART_FRAME, 0, true, 52, 11));
    CHECK(ev[0].mouse_button.double_click);
    pointer_to(300, 200, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_motion(&ev[0], 2, FC_PART_FRAME, 100, 50));
    CHECK(window2_at(200, 150));
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(n == 1 && is_button(&ev[0], 2, FC_PART_FRAME, 0, false, 100, 50));
    CHECK(!ev[0].mouse_button.double_click);
    CHECK(window2_at(200, 150));

    motion(2, false);
    flush();
    press_at(252, 161);   // a third: a first again, so it drags
    pointer_to(272, 181, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    buttons(0);
    n = events(ev, MAX_EVENTS);
    CHECK(count_type(ev, n, FC_EV_MOUSE_BUTTON) == 0);
    CHECK(n >= 1 && is_configured(&ev[0], 2, 220, 170, 200, 150));
}

// Too slow: the second press drags.
static void test_move_zone_slow(void)
{
    start_with_zones();
    FcEvent ev[MAX_EVENTS];
    CHECK(buttons_after_click(250, 160, ev) == 0);
    wait_vsyncs(25);
    press_at(250, 160);
    CHECK(events(ev, MAX_EVENTS) == 0);
    pointer_to(270, 170, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    flush();
    CHECK(window2_at(220, 160));
    buttons(0);
    int n = events(ev, MAX_EVENTS);
    CHECK(count_type(ev, n, FC_EV_MOUSE_BUTTON) == 0);
}

// A first press whose drag moved the window doesn't count, even when the
// window came back or Esc sent it back: the next quick press drags too.
static void test_move_zone_first_dragged(void)
{
    start_with_zones();
    FcEvent ev[MAX_EVENTS];
    press_at(250, 160);
    flush();   // the drag starts: its first move waits for the next VSync
    pointer_to(270, 160, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    flush();
    CHECK(window2_at(220, 150));
    pointer_to(250, 160, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    flush();
    buttons(0);
    flush();
    CHECK(window2_at(200, 150));
    CHECK(buttons_after_click(250, 160, ev) == 0);
    CHECK(window2_at(200, 150));

    wait_vsyncs(30);   // Esc: the window goes back
    press_at(250, 160);
    flush();
    pointer_to(290, 160, 1 << INPUT_BUTTON_LEFT);
    output_frame();
    flush();
    CHECK(window2_at(240, 150));
    input_key(KEY_ESCAPE, true);
    input_key(KEY_ESCAPE, false);
    pointer_to(250, 160, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    flush();
    CHECK(window2_at(200, 150));
    CHECK(buttons_after_click(250, 160, ev) == 0);

    // 3 px, released before a VSync: the release moves it.
    wait_vsyncs(30);
    press_at(250, 160);
    pointer_to(253, 160, 1 << INPUT_BUTTON_LEFT);
    buttons(0);
    flush();
    CHECK(window2_at(203, 150));
    CHECK(buttons_after_click(253, 160, ev) == 0);
    CHECK(window2_at(203, 150));
}

// Resize zones are never marked: both quick presses resize.
static void test_resize_zone_double_click(void)
{
    start_with_zones();
    FcEvent ev[MAX_EVENTS];
    CHECK(buttons_after_click(397, 298, ev) == 0);
    CHECK(buttons_after_click(397, 298, ev) == 0);
    CHECK(band_off());
}

// Two windows' move zones 4 px apart: a press on each doesn't pair; the
// second window's press is a first, so a quick third there is marked.
// A move-zone press and an ordinary press on the frame don't pair either.
static void test_move_zone_other_window(void)
{
    start_with_zones();
    const FcZone whole[] = { { 0, 0, 0, 0, FC_ZONE_MOVE } };
    define_zones(1, whole, 1);
    create(3, 200, 0, 200, 150, 3, 0, FRAME);   // its bottom border ends at y 149
    zone_set(3, 1);
    flush();
    FcEvent ev[MAX_EVENTS];
    CHECK(buttons_after_click(250, 149, ev) == 0);   // window 3: drags nowhere
    CHECK(buttons_after_click(250, 153, ev) == 0);   // window 2's title: drags too
    CHECK(buttons_after_click(250, 153, ev) == 2 && ev[0].mouse_button.double_click);
    CHECK(buttons_after_click(250, 153, ev) == 0);   // a first again

    // Window 2's left border (frame, no zone) right after a move-zone press.
    wait_vsyncs(30);
    CHECK(buttons_after_click(203, 160, ev) == 0);
    CHECK(buttons_after_click(201, 160, ev) == 2 && !ev[0].mouse_button.double_click);
    CHECK(buttons_after_click(203, 160, ev) == 0);   // and the other way round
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
    test_zone_builders_and_parser();
    test_frame_button_click();
    test_frame_button_slide_off();
    test_zones_left_button_only();
    test_zone_order_and_empty();
    test_zone_sets();
    test_zone_sets_cleared();
    test_frame_button_window_changes();
    test_drag_moves();
    test_drag_nowhere();
    test_drag_cancel();
    test_drag_other_buttons();
    test_drag_edges_and_host();
    test_drag_mode_switch();
    test_drag_follows_the_beam();
    test_resize_parser();
    test_resize_corner();
    test_resize_edges();
    test_resize_minimum();
    test_resize_nowhere();
    test_resize_cancel();
    test_resize_host_changes();
    test_resize_mode_switch();
    test_resize_grab_inside();
    test_double_click_parser();
    test_double_click();
    test_double_click_time();
    test_double_click_distance();
    test_double_click_same_target();
    test_double_click_graphics_mode();
    test_move_zone_double_click();
    test_move_zone_slow();
    test_move_zone_first_dragged();
    test_resize_zone_double_click();
    test_move_zone_other_window();
    fb_free(&card);
    return check_exit_code();
}
