// GUI mode (section 17) through the test emulator: entering and leaving it
// with the mode switch, the root and its Expose, set target (0x94) and
// drawing through the target (task 17.2); the local command entry point
// the demo's built-in host uses (comm_local.h); create and destroy (0x90,
// 0x91), stacking, clipping to what shows, and Exposes (task 17.3); frame
// and client through insets, set target on the frame, set insets (0x95)
// (task 17.4); placement by the card, the default size and "configured"
// (task 17.5); configure (0x92): moves copy, resizes expose (task 17.6).
#include "check.h"

#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm/comm_local.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"
#include "gui/windows.h"
#include "output/output.h"

#include <string.h>

static Framebuffer card;

// Every byte the card sends back (MISO, also while commands go out) is
// parsed here, so no event is missed.
enum { MAX_GOT = 4096 };
static FcParser stream;
static FcEvent got[MAX_GOT];
static int got_n;

static void collect(const uint8_t *rx, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        FcEvent ev;
        if (fc_parser_feed(&stream, rx[i], &ev) && got_n < MAX_GOT)
            got[got_n++] = ev;
    }
}

// The events collected so far (up to max), then forgets them.
static int take_events(FcEvent *events, int max)
{
    int n = got_n < max ? got_n : max;
    memcpy(events, got, (size_t)n * sizeof *events);
    got_n = 0;
    return n;
}

static void start_card(void)
{
    fb_free(&card);
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(comm_init(&card));
    fc_parser_init(&stream);
    got_n = 0;
}

static void send(const uint8_t *bytes, int len)
{
    static uint8_t rx[256];
    CHECK(len > 0 && len <= (int)sizeof rx);
    if (len > 0 && len <= (int)sizeof rx) {
        comm_test_transfer(bytes, rx, (size_t)len);
        collect(rx, (size_t)len);
    }
}

// Runs commands inside the card (comm_local.h): no event bytes clocked out.
static void local(const uint8_t *bytes, int len)
{
    CHECK(len > 0);
    if (len > 0)
        comm_local_send(bytes, (size_t)len);
}

static void switch_mode(FcMode mode, FcResolution resolution)
{
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, mode, resolution));
}

static void set_target(uint16_t window, FcPart part)
{
    uint8_t b[4];
    send(b, fc_set_target(b, sizeof b, window, part));
}

static void rect(int x, int y, int w, int h, uint8_t color)
{
    uint8_t b[16];
    send(b, fc_rect(b, sizeof b, (int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h, color, true));
}

// Reads n bytes of the event stream.
static void read_stream(uint8_t *rx, size_t n)
{
    uint8_t tx[64];
    memset(tx, 0xFF, sizeof tx);
    comm_test_transfer(tx, rx, n);
}

// The events waiting (up to 64 bytes of them) and any collected while
// sending, parsed (up to max); returns how many.
static int read_events(FcEvent *events, int max)
{
    uint8_t rx[64];
    read_stream(rx, sizeof rx);
    collect(rx, sizeof rx);
    return take_events(events, max);
}

// The info answer's mode byte. Events still queued are read and dropped
// first.
static uint8_t info_mode(void)
{
    FcEvent ev[4];
    read_events(ev, 4);
    uint8_t b[1];
    send(b, fc_info(b, sizeof b));
    CHECK(read_events(ev, 4) == 1 && ev[0].type == FC_EV_INFO);
    return (uint8_t)(ev[0].info.mode << 4 | ev[0].info.resolution);
}

static void create(FcWindow w)
{
    uint8_t b[24];
    send(b, fc_create_window(b, sizeof b, &w));
}

static void destroy(uint16_t id)
{
    uint8_t b[4];
    send(b, fc_destroy_window(b, sizeof b, id));
}

// Every event waiting and collected, parsed (up to max); returns how many.
static int drain(FcEvent *events, int max)
{
    uint8_t rx[64];
    bool idle = false;
    while (!idle) {
        read_stream(rx, sizeof rx);
        collect(rx, sizeof rx);
        idle = true;
        for (size_t i = 0; i < sizeof rx; i++)
            idle &= rx[i] == 0xFF;
    }
    return take_events(events, max);
}

static bool is_part_expose(const FcEvent *ev, uint16_t window, FcPart part, int x, int y, int w,
                           int h, int count)
{
    return ev->type == FC_EV_EXPOSE && ev->window == window && ev->part == part
           && ev->expose.x == x && ev->expose.y == y && ev->expose.w == w && ev->expose.h == h
           && ev->expose.count == count;
}

static bool is_expose(const FcEvent *ev, uint16_t window, int x, int y, int w, int h,
                      int count)
{
    return is_part_expose(ev, window, FC_PART_CLIENT, x, y, w, h, count);
}

// The total area of n Exposes, all of window's part.
static int exposed_area(const FcEvent *ev, int n, uint16_t window, FcPart part)
{
    int area = 0;
    for (int i = 0; i < n; i++)
        if (ev[i].type == FC_EV_EXPOSE && ev[i].window == window && ev[i].part == part)
            area += ev[i].expose.w * ev[i].expose.h;
    return area;
}

// GUI mode at 640x480 with the root's Expose read.
static void start_gui(void)
{
    start_card();
    switch_mode(FC_MODE_GUI, FC_RESOLUTION_640X480);
    FcEvent ev[4];
    read_events(ev, 4);
}

// Pixels of a screen rectangle all of one color.
static bool area_is(int x, int y, int w, int h, uint8_t color)
{
    for (int v = y; v < y + h; v++)
        for (int u = x; u < x + w; u++)
            if (fb_get_pixel(&card, (int16_t)u, (int16_t)v) != color)
                return false;
    return true;
}

static uint8_t screen_pixel(int x, int y)
{
    return fb_get_pixel(&card, (int16_t)x, (int16_t)y);
}

static bool all_pixels(uint8_t color)
{
    for (int y = 0; y < card.height; y++)
        for (int x = 0; x < card.width; x++)
            if (fb_get_pixel(&card, (int16_t)x, (int16_t)y) != color)
                return false;
    return true;
}

static void test_builders(void)
{
    uint8_t c[24];
    CHECK(fc_create_window(c, sizeof c, &(FcWindow){
              .id = 0x0102, .x = -2, .y = 0x0304, .w = 0x0506, .h = 7, .background = 9,
              .flags = FC_WINDOW_POPUP | FC_WINDOW_MOTION,
              .insets = { .top = 1, .left = 2, .bottom = 3, .right = 0x0A0B } })
          == 21);
    static const uint8_t create_bytes[21] = { 0x90, 0x02, 0x01, 0xFE, 0xFF, 0x04, 0x03,
                                              0x06, 0x05, 0x07, 0x00, 9, 3, 1, 0, 2, 0,
                                              3, 0, 0x0B, 0x0A };
    CHECK(memcmp(c, create_bytes, sizeof create_bytes) == 0);
    CHECK(fc_create_window(c, 20, &(FcWindow){ .id = 1 }) == -1);
    CHECK(fc_destroy_window(c, sizeof c, 0x0807) == 3);
    CHECK(c[0] == 0x91 && c[1] == 0x07 && c[2] == 0x08);
    CHECK(fc_destroy_window(c, 2, 1) == -1);

    uint8_t b[8];
    CHECK(fc_mode_switch(b, sizeof b, FC_MODE_GUI, FC_RESOLUTION_320X240) == 2);
    CHECK(b[0] == 0x01 && b[1] == 0x32);
    CHECK(fc_set_target(b, sizeof b, 0x1234, FC_PART_FRAME) == 4);
    CHECK(b[0] == 0x94 && b[1] == 0x34 && b[2] == 0x12 && b[3] == 1);
    CHECK(fc_set_target(b, 3, 0, FC_PART_CLIENT) == -1);

    CHECK(fc_set_insets(c, sizeof c, 0x0102, (FcInsets){ .top = 0x0304, .left = 5, .bottom = 6,
                                                         .right = 0x0708 }) == 11);
    static const uint8_t insets_bytes[11] = { 0x95, 0x02, 0x01, 0x04, 0x03, 5, 0, 6, 0,
                                              0x08, 0x07 };
    CHECK(memcmp(c, insets_bytes, sizeof insets_bytes) == 0);
    CHECK(fc_set_insets(c, 10, 1, (FcInsets){}) == -1);

    CHECK(fc_configure_window(c, sizeof c, 0x0102, -2, 0x0304, 0x0506, 7) == 11);
    static const uint8_t configure_bytes[11] = { 0x92, 0x02, 0x01, 0xFE, 0xFF, 0x04, 0x03,
                                                 0x06, 0x05, 0x07, 0x00 };
    CHECK(memcmp(c, configure_bytes, sizeof configure_bytes) == 0);
    CHECK(fc_configure_window(c, 10, 1, 0, 0, 1, 1) == -1);
}

// Entering GUI mode: the root fills the screen with black and the card
// sends one Expose for all of it (exact bytes, then parsed).
static void test_enter_exposes_root(void)
{
    start_card();
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 9));
    switch_mode(FC_MODE_GUI, FC_RESOLUTION_640X480);
    CHECK(gui_active());
    CHECK(all_pixels(0));
    CHECK(comm_irq());
    uint8_t rx[15];
    read_stream(rx, sizeof rx);
    static const uint8_t expose[14] = { 5, 0, 0, 0, 0, 0, 0, 0, 0, 0x80, 0x02, 0xE0, 0x01, 0 };
    CHECK(memcmp(rx, expose, sizeof expose) == 0);
    CHECK(rx[14] == 0xFF);   // only that one
    CHECK(!comm_irq());

    FcParser p;
    fc_parser_init(&p);
    FcEvent ev = {};
    bool done = false;
    for (size_t i = 0; i < sizeof expose; i++)
        done = fc_parser_feed(&p, expose[i], &ev);
    CHECK(done && ev.type == FC_EV_EXPOSE && ev.window == 0 && ev.part == FC_PART_CLIENT);
    CHECK(ev.expose.x == 0 && ev.expose.y == 0 && ev.expose.w == 640 && ev.expose.h == 480);
    CHECK(ev.expose.count == 0);

    CHECK(info_mode() == 0x30);   // GUI mode, 640x480
}

// The root's client area is the whole screen: drawing lands where it would
// in graphics mode. Its frame is empty: drawing there touches nothing.
static void test_drawing_through_the_target(void)
{
    start_card();
    switch_mode(FC_MODE_GUI, FC_RESOLUTION_640X480);
    FcEvent ev[4];
    read_events(ev, 4);

    rect(10, 20, 5, 5, 7);   // the root's client area is the target at first
    CHECK(fb_get_pixel(&card, 10, 20) == 7 && fb_get_pixel(&card, 14, 24) == 7);
    CHECK(fb_get_pixel(&card, 15, 20) == 0);

    set_target(0, FC_PART_FRAME);
    rect(100, 100, 5, 5, 3);
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 3));
    CHECK(fb_get_pixel(&card, 100, 100) == 0 && fb_get_pixel(&card, 10, 20) == 7);

    set_target(0, FC_PART_CLIENT);
    rect(100, 100, 5, 5, 3);
    CHECK(fb_get_pixel(&card, 100, 100) == 3);
    send(b, fc_clear(b, sizeof b, 4));
    CHECK(all_pixels(4));
}

// A target that doesn't exist (no such window, unknown part) leaves no
// target: drawing commands, lists and streams included, are read and
// dropped, and the next command still runs.
static void test_no_target_drops_drawing(void)
{
    start_card();
    switch_mode(FC_MODE_GUI, FC_RESOLUTION_640X480);
    FcEvent ev[4];
    read_events(ev, 4);

    set_target(5, FC_PART_CLIENT);
    rect(0, 0, 8, 8, 6);
    uint8_t b[64];
    static const FcPoint points[] = { { 1, 1 }, { 2, 2 }, { 3, 3 } };
    send(b, fc_pixels(b, sizeof b, points, 3, 6));
    send(b, fc_text(b, sizeof b, 0, 0, FC_FONT_FORTUNA, 6, 6, "Hi", 2));
    CHECK(all_pixels(0));
    CHECK(info_mode() == 0x30);   // still in step

    set_target(0, FC_PART_CLIENT);
    rect(0, 0, 8, 8, 6);
    CHECK(fb_get_pixel(&card, 0, 0) == 6);

    send((const uint8_t[]){ 0x94, 0, 0, 2 }, 4);   // part 2: unknown
    rect(20, 0, 8, 8, 6);
    CHECK(fb_get_pixel(&card, 20, 0) == 0);
}

// Outside GUI mode set target is dropped and drawing goes on as before.
static void test_set_target_outside_gui_mode(void)
{
    start_card();
    set_target(0, FC_PART_FRAME);
    rect(0, 0, 4, 4, 5);
    CHECK(fb_get_pixel(&card, 0, 0) == 5);
    CHECK(!gui_active());
    CHECK(info_mode() == 0x10);
}

// Any mode switch destroys the windows; a GUI-to-GUI switch makes a new
// root with its own Expose. A rejected switch keeps GUI mode as it was.
static void test_mode_switches(void)
{
    start_card();
    switch_mode(FC_MODE_GUI, FC_RESOLUTION_640X480);
    FcEvent ev[4];
    read_events(ev, 4);

    set_target(0, FC_PART_FRAME);
    send((const uint8_t[]){ 0x01, 0x3F }, 2);   // reserved resolution: rejected
    CHECK(read_events(ev, 4) == 0);   // no new Expose
    CHECK(gui_active() && info_mode() == 0x30);
    rect(0, 0, 4, 4, 5);
    CHECK(fb_get_pixel(&card, 0, 0) == 0);   // the target is still the frame

    switch_mode(FC_MODE_GUI, FC_RESOLUTION_320X240);
    CHECK(card.width == 320 && gui_active());
    CHECK(read_events(ev, 4) == 1 && ev[0].type == FC_EV_EXPOSE);
    CHECK(ev[0].expose.w == 320 && ev[0].expose.h == 240);
    rect(0, 0, 4, 4, 5);   // a new root: its client area is the target again
    CHECK(fb_get_pixel(&card, 0, 0) == 5);
    CHECK(info_mode() == 0x32);

    switch_mode(FC_MODE_DOUBLE, FC_RESOLUTION_320X240);
    CHECK(read_events(ev, 4) == 0);
    CHECK(!gui_active() && info_mode() == 0x22);

    switch_mode(FC_MODE_GUI, FC_RESOLUTION_640X480);
    CHECK(gui_active());
    read_events(ev, 4);
    switch_mode(FC_MODE_TERMINAL, FC_RESOLUTION_640X480);
    CHECK(!gui_active());
    CHECK(info_mode() >> 4 == 0);
    switch_mode(FC_MODE_GUI, FC_RESOLUTION_640X480);
    CHECK(gui_active() && info_mode() == 0x30);
    comm_stop();
    output_stop();
}

// comm_local_send runs whole commands at once through the dispatcher; a
// command cut off at the end is dropped, and the next call starts clean.
static void test_local_send(void)
{
    start_card();
    uint8_t b[32];
    int n = fc_rect(b, sizeof b, 0, 0, 2, 2, 9, true);
    int m = fc_rect(b + n, sizeof b - (size_t)n, 4, 0, 2, 2, 9, true);
    comm_local_send(b, (size_t)(n + m - 3));   // the second rect cut off
    CHECK(fb_get_pixel(&card, 0, 0) == 9 && fb_get_pixel(&card, 4, 0) == 0);

    static const FcPoint points[] = { { 10, 0 }, { 11, 0 }, { 12, 0 } };
    n = fc_pixels(b, sizeof b, points, 3, 8);
    comm_local_send(b, (size_t)n - 2);   // a list cut off: its last item
    CHECK(fb_get_pixel(&card, 11, 0) == 8 && fb_get_pixel(&card, 12, 0) == 0);
    n = fc_rect(b, sizeof b, 20, 0, 2, 2, 7, true);
    comm_local_send(b, (size_t)n);
    CHECK(fb_get_pixel(&card, 20, 0) == 7);

    n = fc_echo(b, sizeof b, 0x5A);
    comm_local_send(b, (size_t)n);
    CHECK(comm_local_event_byte() == 4 && comm_local_event_byte() == 0
          && comm_local_event_byte() == 0x5A);
    CHECK(comm_local_event_byte() == 0xFF);
}

// Create: the window shows on top, filled with its background, with one
// Expose for all of it in its own coordinates. Drawing into it is moved to
// its corner and clipped to it.
static void test_create_and_draw(void)
{
    start_gui();
    create((FcWindow){ .id = 7, .x = 100, .y = 50, .w = 200, .h = 100, .background = 15 });
    FcEvent ev[8];
    CHECK(drain(ev, 8) == 1 && is_expose(&ev[0], 7, 0, 0, 200, 100, 0));
    CHECK(area_is(100, 50, 200, 100, 15));
    CHECK(area_is(99, 50, 1, 100, 0) && area_is(300, 50, 1, 100, 0));
    CHECK(gui_active() && info_mode() == 0x30);

    set_target(7, FC_PART_CLIENT);
    rect(-10, -10, 20, 20, 4);   // half outside, top-left
    CHECK(screen_pixel(100, 50) == 4 && screen_pixel(109, 59) == 4);
    CHECK(screen_pixel(99, 50) == 0 && screen_pixel(100, 49) == 0 && screen_pixel(110, 50) == 15);
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 3));
    CHECK(area_is(100, 50, 200, 100, 3) && screen_pixel(99, 49) == 0);

    set_target(7, FC_PART_FRAME);   // no insets, no frame
    send(b, fc_clear(b, sizeof b, 6));
    CHECK(area_is(100, 50, 200, 100, 3));
}

// Windows stack in creation order; popups stay above normal windows
// created after them. Drawing into a window doesn't touch what covers it,
// and a fully covered window draws nothing.
static void test_stacking_and_clipping(void)
{
    start_gui();
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 100, .h = 100, .background = 1 });
    create((FcWindow){ .id = 9, .x = 80, .y = 80, .w = 40, .h = 40, .background = 9,
                       .flags = FC_WINDOW_POPUP });
    create((FcWindow){ .id = 2, .x = 50, .y = 50, .w = 100, .h = 100, .background = 2 });
    FcEvent ev[8];
    int n = drain(ev, 8);
    CHECK(n == 6);   // window 2 shows around the popup: four pieces
    CHECK(is_expose(&ev[0], 1, 0, 0, 100, 100, 0) && is_expose(&ev[1], 9, 0, 0, 40, 40, 0));
    CHECK(ev[2].window == 2 && ev[2].expose.count == 3 && ev[5].expose.count == 0);
    CHECK(screen_pixel(60, 60) == 2 && screen_pixel(90, 90) == 9 && screen_pixel(130, 130) == 2);
    CHECK(screen_pixel(10, 10) == 1 && screen_pixel(70, 30) == 1);

    set_target(1, FC_PART_CLIENT);
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 5));
    CHECK(screen_pixel(10, 10) == 5 && screen_pixel(99, 49) == 5 && screen_pixel(60, 60) == 2);
    set_target(2, FC_PART_CLIENT);
    send(b, fc_clear(b, sizeof b, 6));
    CHECK(screen_pixel(60, 60) == 6 && screen_pixel(90, 90) == 9 && screen_pixel(149, 149) == 6);
    CHECK(screen_pixel(49, 49) == 5);

    create((FcWindow){ .id = 3, .x = 0, .y = 0, .w = 100, .h = 100, .background = 3 });
    drain(ev, 8);
    set_target(1, FC_PART_CLIENT);   // covered: nothing to draw
    send(b, fc_clear(b, sizeof b, 7));
    CHECK(screen_pixel(10, 10) == 3 && screen_pixel(60, 60) == 3);
    CHECK(info_mode() == 0x30);
}

// Destroy: the windows below get Exposes (topmost first) for what shows
// again, filled with their backgrounds; background none isn't filled. The
// target window going leaves no target.
static void test_destroy_exposes_below(void)
{
    start_gui();
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 100, .h = 100,
                       .background = FC_BACKGROUND_NONE });
    create((FcWindow){ .id = 2, .x = 50, .y = 50, .w = 100, .h = 100, .background = 2 });
    FcEvent ev[8];
    drain(ev, 8);
    CHECK(screen_pixel(10, 10) == 0);   // window 1 wasn't filled
    set_target(1, FC_PART_CLIENT);
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 1));
    set_target(2, FC_PART_CLIENT);

    destroy(2);
    int n = drain(ev, 8);
    CHECK(n == 3);
    CHECK(is_expose(&ev[0], 1, 50, 50, 50, 50, 0));   // window 1's corner, its coordinates
    // The root: what window 2 covered outside window 1 (an L, two pieces).
    CHECK(ev[1].window == 0 && ev[1].expose.count == 1 && ev[2].window == 0
          && ev[2].expose.count == 0);
    CHECK(ev[1].expose.w * ev[1].expose.h + ev[2].expose.w * ev[2].expose.h == 7500);
    CHECK(screen_pixel(60, 60) == 2);    // window 1's background is none: left as it was
    CHECK(screen_pixel(120, 120) == 0);  // the root is black
    CHECK(screen_pixel(10, 10) == 1);

    send(b, fc_clear(b, sizeof b, 8));   // window 2 was the target: dropped
    CHECK(screen_pixel(120, 120) == 0 && screen_pixel(10, 10) == 1);
    CHECK(info_mode() == 0x30);
}

// Destroy drops the window's queued events, and only its own. (Run inside
// the card: SPI bytes sent would clock queued events out meanwhile.)
static void test_destroy_drops_events(void)
{
    start_gui();
    uint8_t b[32];
    local(b, fc_create_window(b, sizeof b, &(FcWindow){ .id = 1, .w = 10, .h = 10 }));
    local(b, fc_create_window(b, sizeof b, &(FcWindow){ .id = 2, .x = 200, .w = 10, .h = 10 }));
    local(b, fc_echo(b, sizeof b, 0x42));
    local(b, fc_destroy_window(b, sizeof b, 2));
    FcEvent ev[8];
    int n = drain(ev, 8);
    CHECK(n == 3);   // window 1's Expose, the echo, the root's Expose under window 2
    CHECK(is_expose(&ev[0], 1, 0, 0, 10, 10, 0));
    CHECK(ev[1].type == FC_EV_ECHO && ev[1].echo == 0x42);
    CHECK(is_expose(&ev[2], 0, 200, 0, 10, 10, 0));
}

// Bad creates and destroys are read whole, dropped, and change nothing.
static void test_dropped_commands(void)
{
    start_card();
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 10, .h = 10, .background = 5 });
    destroy(0);
    CHECK(screen_pixel(0, 0) == 0 && info_mode() == 0x10);   // not in GUI mode

    start_gui();
    create((FcWindow){ .id = 0, .x = 0, .y = 0, .w = 10, .h = 10, .background = 5 });
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 10, .h = 10, .background = 5,
                       .flags = 1 << 2 });
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 10, .background = 5 });
    create((FcWindow){ .id = 1, .x = FC_PLACE_AUTO, .y = FC_PLACE_AUTO, .h = 10,
                       .background = 5 });
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 10, .h = 10, .background = 5,
                       .flags = FC_WINDOW_POPUP, .insets = { .top = 2 } });
    destroy(0);
    destroy(1);
    FcEvent ev[8];
    CHECK(drain(ev, 8) == 0);
    CHECK(screen_pixel(0, 0) == 0 && info_mode() == 0x30);

    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 10, .h = 10, .background = 5 });
    create((FcWindow){ .id = 1, .x = 20, .y = 0, .w = 10, .h = 10, .background = 6 });   // in use
    CHECK(drain(ev, 8) == 1 && screen_pixel(20, 0) == 0);

}

static bool is_configured(const FcEvent *ev, uint16_t window, int x, int y, int w, int h)
{
    return ev->type == FC_EV_CONFIGURED && ev->window == window && ev->configured.x == x
           && ev->configured.y == y && ev->configured.w == w && ev->configured.h == h;
}

// Placed by the card: "configured" with the geometry, then the Expose; the
// window really is there.
static void test_placement(void)
{
    start_gui();
    create((FcWindow){ .id = 1, .x = FC_PLACE_AUTO, .y = FC_PLACE_AUTO, .w = 100, .h = 50,
                       .background = 4 });
    FcEvent ev[8];
    CHECK(drain(ev, 8) == 2);
    CHECK(is_configured(&ev[0], 1, 24, 24, 100, 50));
    CHECK(is_expose(&ev[1], 1, 0, 0, 100, 50, 0));
    CHECK(area_is(24, 24, 100, 50, 4) && screen_pixel(23, 24) == 0 && screen_pixel(124, 24) == 0);

    // The cascade goes on whatever the windows in between: given positions
    // don't move it, and neither does a destroy.
    create((FcWindow){ .id = 2, .x = 300, .y = 10, .w = 20, .h = 20, .background = 2 });
    CHECK(drain(ev, 8) == 1 && ev[0].type == FC_EV_EXPOSE);   // no configured
    destroy(1);
    drain(ev, 8);
    create((FcWindow){ .id = 3, .x = FC_PLACE_AUTO, .y = FC_PLACE_AUTO, .w = 100, .h = 50,
                       .background = 3, .insets = { .top = 10 } });
    CHECK(drain(ev, 8) == 3 && is_configured(&ev[0], 3, 48, 48, 100, 50));
    CHECK(is_part_expose(&ev[1], 3, FC_PART_CLIENT, 0, 0, 100, 40, 1));   // the frame: the bar
    CHECK(is_part_expose(&ev[2], 3, FC_PART_FRAME, 0, 0, 100, 10, 0));
    create((FcWindow){ .id = 4, .x = FC_PLACE_AUTO, .y = FC_PLACE_AUTO, .w = 10, .h = 10,
                       .flags = FC_WINDOW_POPUP });
    CHECK(drain(ev, 8) == 2 && is_configured(&ev[0], 4, 72, 72, 10, 10));

    // Only one of x and y at -32768 is a position like any other.
    create((FcWindow){ .id = 5, .x = FC_PLACE_AUTO, .y = 0, .w = 10, .h = 10 });
    CHECK(drain(ev, 8) == 0);   // off the screen: nothing shows, nothing to expose
    CHECK(gui_part_area(5, GUI_PART_CLIENT).w == 10);
}

// The cascade starts again at the top-left when the next window would leave
// the screen, and on entering GUI mode again. A window too large even there
// goes there anyway.
static void test_placement_wraps(void)
{
    start_gui();
    FcEvent ev[8];
    int y = 0;
    for (uint16_t id = 1; id <= 20; id++) {
        create((FcWindow){ .id = id, .x = FC_PLACE_AUTO, .y = FC_PLACE_AUTO, .w = 400, .h = 200,
                           .background = FC_BACKGROUND_NONE });
        drain(ev, 8);
        CHECK(ev[0].type == FC_EV_CONFIGURED && ev[0].configured.x == ev[0].configured.y);
        y = ev[0].configured.y;
        if (id == 10)
            CHECK(y == 240);   // 240 + 200 = 440: fits the 480 rows; 400 wide: 640
        if (id == 11)
            CHECK(y == 24);    // 264 + 400 = 664 > 640: back to the start
    }
    CHECK(y == 24 * 10);

    start_gui();
    create((FcWindow){ .id = 1, .x = FC_PLACE_AUTO, .y = FC_PLACE_AUTO, .w = 20, .h = 20 });
    CHECK(drain(ev, 8) == 2 && is_configured(&ev[0], 1, 24, 24, 20, 20));
    create((FcWindow){ .id = 2, .x = FC_PLACE_AUTO, .y = FC_PLACE_AUTO, .w = 700, .h = 20 });
    CHECK(drain(ev, 8) == 2 && is_configured(&ev[0], 2, 24, 24, 700, 20));
    CHECK(is_expose(&ev[1], 2, 0, 0, 616, 20, 0));   // what is on the screen
}

// w = h = 0: half the screen each way, at the given position or placed.
static void test_default_size(void)
{
    start_gui();
    create((FcWindow){ .id = 1, .x = 10, .y = 20, .background = 6 });
    FcEvent ev[8];
    CHECK(drain(ev, 8) == 2 && is_configured(&ev[0], 1, 10, 20, 320, 240));
    CHECK(is_expose(&ev[1], 1, 0, 0, 320, 240, 0));
    CHECK(area_is(10, 20, 320, 240, 6) && screen_pixel(330, 20) == 0);
    create((FcWindow){ .id = 2, .x = FC_PLACE_AUTO, .y = FC_PLACE_AUTO });
    CHECK(drain(ev, 8) == 2 && is_configured(&ev[0], 2, 24, 24, 320, 240));

    start_card();
    switch_mode(FC_MODE_GUI, FC_RESOLUTION_320X240);
    drain(ev, 8);
    create((FcWindow){ .id = 1, .x = FC_PLACE_AUTO, .y = FC_PLACE_AUTO });
    CHECK(drain(ev, 8) == 2 && is_configured(&ev[0], 1, 24, 24, 160, 120));
}

static void set_insets(uint16_t window, FcInsets insets)
{
    uint8_t b[16];
    send(b, fc_set_insets(b, sizeof b, window, insets));
}

// A window with insets: its client area first, then its frame (the ring
// around it, four pieces), each in its own coordinates, both filled. Each
// part is a target of its own: client drawing starts at the client's
// corner, frame drawing at the window's, and neither touches the other.
static void test_frame_and_client(void)
{
    start_gui();
    create((FcWindow){ .id = 5, .x = 100, .y = 50, .w = 200, .h = 100, .background = 15,
                       .insets = { .top = 20, .left = 4, .bottom = 4, .right = 4 } });
    FcEvent ev[8];
    CHECK(drain(ev, 8) == 5);
    CHECK(is_expose(&ev[0], 5, 0, 0, 192, 76, 4));
    for (int i = 1; i < 5; i++)
        CHECK(ev[i].part == FC_PART_FRAME && ev[i].expose.count == 4 - i);
    CHECK(exposed_area(ev, 5, 5, FC_PART_FRAME) == 200 * 100 - 192 * 76);
    CHECK(area_is(100, 50, 200, 100, 15));

    set_target(5, FC_PART_CLIENT);
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 3));
    CHECK(area_is(104, 70, 192, 76, 3));
    CHECK(area_is(100, 50, 200, 20, 15) && area_is(100, 146, 200, 4, 15));
    rect(0, 0, 1, 1, 9);
    CHECK(screen_pixel(104, 70) == 9);
    rect(-5, -5, 300, 2, 9);   // above the client area: in the frame, not drawn
    CHECK(area_is(100, 50, 200, 20, 15));

    set_target(5, FC_PART_FRAME);
    rect(0, 0, 200, 100, 6);   // the whole window: only the frame changes
    CHECK(area_is(100, 50, 200, 20, 6) && area_is(100, 50, 4, 100, 6));
    CHECK(area_is(296, 50, 4, 100, 6) && area_is(100, 146, 200, 4, 6));
    CHECK(screen_pixel(104, 70) == 9 && area_is(105, 70, 191, 76, 3));
    send(b, fc_clear(b, sizeof b, 7));   // clear fills the frame only
    CHECK(area_is(100, 50, 200, 20, 7) && area_is(105, 70, 191, 76, 3));
    CHECK(screen_pixel(99, 49) == 0 && screen_pixel(300, 150) == 0);
}

// A window going away exposes both parts of the window below, each in its
// own coordinates; a covered frame isn't drawn into.
static void test_covered_frame(void)
{
    start_gui();
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 100, .h = 100, .background = 1,
                       .insets = { .top = 20 } });
    create((FcWindow){ .id = 2, .x = 0, .y = 0, .w = 50, .h = 50, .background = 2 });
    FcEvent ev[8];
    drain(ev, 8);
    set_target(1, FC_PART_FRAME);
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 5));
    CHECK(screen_pixel(10, 10) == 2 && screen_pixel(60, 10) == 5 && screen_pixel(60, 30) == 1);

    destroy(2);
    CHECK(drain(ev, 8) == 2);
    CHECK(is_expose(&ev[0], 1, 0, 0, 50, 30, 1));
    CHECK(is_part_expose(&ev[1], 1, FC_PART_FRAME, 0, 0, 50, 20, 0));
    CHECK(area_is(0, 0, 50, 50, 1));
}

// Set insets exposes the whole window again, both parts, filled; the
// target follows the new client corner. Insets larger than the window
// leave only a frame; insets 0 only a client area.
static void test_set_insets(void)
{
    start_gui();
    create((FcWindow){ .id = 3, .x = 10, .y = 10, .w = 60, .h = 40, .background = 4 });
    FcEvent ev[8];
    drain(ev, 8);
    set_target(3, FC_PART_CLIENT);
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 9));

    set_insets(3, (FcInsets){ .top = 10, .left = 2, .bottom = 2, .right = 2 });
    CHECK(drain(ev, 8) == 5);
    CHECK(is_expose(&ev[0], 3, 0, 0, 56, 28, 4));
    CHECK(exposed_area(ev, 5, 3, FC_PART_FRAME) == 60 * 40 - 56 * 28);
    CHECK(ev[4].expose.count == 0);
    CHECK(area_is(10, 10, 60, 40, 4));   // refilled
    rect(0, 0, 1, 1, 9);
    CHECK(screen_pixel(12, 20) == 9 && screen_pixel(10, 10) == 4);

    set_insets(3, (FcInsets){ .top = 10, .left = 2, .bottom = 2, .right = 2 });   // the same
    CHECK(drain(ev, 8) == 0 && screen_pixel(12, 20) == 9);

    set_insets(3, (FcInsets){ .top = 30, .bottom = 10 });   // no room for a client area
    CHECK(drain(ev, 8) == 1 && is_part_expose(&ev[0], 3, FC_PART_FRAME, 0, 0, 60, 40, 0));
    send(b, fc_clear(b, sizeof b, 9));   // the client area is empty: nothing drawn
    CHECK(area_is(10, 10, 60, 40, 4));
    set_target(3, FC_PART_FRAME);
    send(b, fc_clear(b, sizeof b, 8));
    CHECK(area_is(10, 10, 60, 40, 8));

    set_insets(3, (FcInsets){});   // no frame left
    CHECK(drain(ev, 8) == 1 && is_expose(&ev[0], 3, 0, 0, 60, 40, 0));
    send(b, fc_clear(b, sizeof b, 9));
    CHECK(area_is(10, 10, 60, 40, 4));
    CHECK(info_mode() == 0x30);
}

// Set insets is dropped for the root, a popup, an unknown window and
// outside GUI mode; a create with insets on a popup too.
static void test_set_insets_dropped(void)
{
    start_card();
    set_insets(0, (FcInsets){ .top = 5 });
    CHECK(info_mode() == 0x10);

    start_gui();
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 50, .h = 50, .background = 1,
                       .flags = FC_WINDOW_POPUP });
    FcEvent ev[8];
    drain(ev, 8);
    set_insets(0, (FcInsets){ .top = 5 });
    set_insets(1, (FcInsets){ .top = 5 });
    set_insets(2, (FcInsets){ .top = 5 });
    CHECK(drain(ev, 8) == 0);
    set_target(0, FC_PART_FRAME);
    rect(0, 0, 640, 480, 6);
    CHECK(screen_pixel(100, 100) == 0 && info_mode() == 0x30);
}

// The table holds FORTUNA_GUI_MAX_WINDOWS, root included.
static void test_table_full(void)
{
    start_gui();
    FcEvent ev[4];
    for (int i = 1; i < FORTUNA_GUI_MAX_WINDOWS; i++) {
        create((FcWindow){ .id = (uint16_t)i, .x = (int16_t)(i * 4), .y = 0, .w = 4, .h = 4,
                           .background = 1 });
        CHECK(drain(ev, 4) == 1);
    }
    create((FcWindow){ .id = 999, .x = 0, .y = 100, .w = 4, .h = 4, .background = 1 });
    CHECK(drain(ev, 4) == 0 && screen_pixel(0, 100) == 0);
    destroy(1);
    drain(ev, 4);
    create((FcWindow){ .id = 999, .x = 0, .y = 100, .w = 4, .h = 4, .background = 1 });
    CHECK(drain(ev, 4) == 1 && screen_pixel(0, 100) == 1);
}

// A part showing in more than GUI_EXPOSE_RECTS pieces gets one Expose
// around them all; only the visible pieces are filled.
static void test_many_pieces_one_expose(void)
{
    start_gui();
    create((FcWindow){ .id = 10, .x = 20, .y = 20, .w = 10, .h = 10, .background = 9,
                       .flags = FC_WINDOW_POPUP });
    create((FcWindow){ .id = 11, .x = 60, .y = 60, .w = 10, .h = 10, .background = 9,
                       .flags = FC_WINDOW_POPUP });
    FcEvent ev[8];
    drain(ev, 8);
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 100, .h = 100, .background = 4 });
    CHECK(drain(ev, 8) == 1 && is_expose(&ev[0], 1, 0, 0, 100, 100, 0));
    CHECK(screen_pixel(25, 25) == 9 && screen_pixel(65, 65) == 9 && screen_pixel(50, 50) == 4);
}

// An Expose is never lost. A queue full of other events drops those first;
// a queue full of one window's Exposes gets them replaced by one Expose of
// the whole window.
static void test_exposes_never_lost(void)
{
    start_gui();
    uint8_t b[2];
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 200, .h = 200, .background = 1 });
    for (int i = 0; i < FORTUNA_EVENT_QUEUE_BYTES / 4 + 10; i++)   // echoes: 4 bytes queued
        local(b, fc_echo(b, sizeof b, (uint8_t)i));
    static FcEvent ev[MAX_GOT];
    int n = drain(ev, MAX_GOT);
    CHECK(n > 1000 && is_expose(&ev[0], 1, 0, 0, 200, 200, 0));
    CHECK(ev[1].type == FC_EV_ECHO);

    // Window 2 over window 1, created and destroyed again and again: each
    // destroy exposes 50x50 of window 1 (window 2's own Expose goes with it).
    int rounds = FORTUNA_EVENT_QUEUE_BYTES / 15 + 20;
    uint8_t c[32];
    for (int i = 0; i < rounds; i++) {
        local(c, fc_create_window(c, sizeof c, &(FcWindow){ .id = 2, .x = 50, .y = 50, .w = 50,
                                                           .h = 50, .background = 2 }));
        local(c, fc_destroy_window(c, sizeof c, 2));
    }
    n = drain(ev, MAX_GOT);
    CHECK(n > 0 && n < rounds);
    bool whole = false, only_window_1 = true;
    for (int i = 0; i < n; i++) {
        only_window_1 &= ev[i].type == FC_EV_EXPOSE && ev[i].window == 1;
        whole |= is_expose(&ev[i], 1, 0, 0, 200, 200, 0);
    }
    CHECK(only_window_1 && whole);
    CHECK(is_expose(&ev[n - 1], 1, 50, 50, 50, 50, 0));   // the newest is still there
}

static void configure(uint16_t id, int x, int y, int w, int h)
{
    uint8_t b[16];
    send(b, fc_configure_window(b, sizeof b, id, (int16_t)x, (int16_t)y, (uint16_t)w,
                                (uint16_t)h));
}

// A pattern drawn into a window's client area (w x h), every pixel its own
// color in a run of 15, so a pixel copied one off shows.
static uint8_t paint_color(int x, int y)
{
    return (uint8_t)(1 + (x + 2 * y) % 15);
}

static void paint(uint16_t window, int w, int h)
{
    set_target(window, FC_PART_CLIENT);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint8_t b[8];
            send(b, fc_pixel(b, sizeof b, (int16_t)x, (int16_t)y, paint_color(x, y)));
        }
}

// Whether the pattern shows at (sx, sy) on screen, for the window's pixels
// in [x0, x1) x [y0, y1).
static bool pattern_at(int sx, int sy, int x0, int y0, int x1, int y1)
{
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (screen_pixel(sx + x, sy + y) != paint_color(x, y))
                return false;
    return true;
}

// A move, fully visible before and after: the pixels come along (odd and
// even offsets, every direction, overlapping the old place), the window
// gets no Expose, the root gets what it uncovered. Drawing follows the
// window.
static void test_move_copies(void)
{
    start_gui();
    create((FcWindow){ .id = 1, .x = 100, .y = 100, .w = 30, .h = 20, .background = 4 });
    FcEvent ev[8];
    drain(ev, 8);
    paint(1, 30, 20);

    configure(1, 110, 105, 30, 20);
    int n = drain(ev, 8);
    CHECK(n == 2 && ev[0].window == 0 && ev[1].window == 0 && ev[1].expose.count == 0);
    CHECK(exposed_area(ev, n, 0, FC_PART_CLIENT) == 30 * 20 - 20 * 15);
    CHECK(pattern_at(110, 105, 0, 0, 30, 20));
    CHECK(area_is(100, 100, 10, 20, 0) && area_is(100, 100, 30, 5, 0));

    static const int steps[][2] = { { 1, 0 }, { -3, 0 }, { 0, -1 }, { 5, 3 }, { -7, -2 } };
    int x = 110, y = 105, failures = 0;
    for (size_t k = 0; k < sizeof steps / sizeof steps[0]; k++) {
        x += steps[k][0];
        y += steps[k][1];
        configure(1, x, y, 30, 20);
        n = drain(ev, 8);
        for (int i = 0; i < n; i++)
            failures += ev[i].window != 0;
        failures += !pattern_at(x, y, 0, 0, 30, 20);
    }
    CHECK(failures == 0);

    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 9));   // the target followed the window
    CHECK(area_is(x, y, 30, 20, 9) && screen_pixel(x - 1, y) == 0);
    CHECK(info_mode() == 0x30);
}

// A move of a window partly covered: what showed and still shows is
// copied; what comes out from under the window above is exposed, filled;
// the window above keeps its pixels.
static void test_move_covered(void)
{
    start_gui();
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 100, .h = 40, .background = 4 });
    create((FcWindow){ .id = 2, .x = 50, .y = 0, .w = 50, .h = 40, .background = 2 });
    FcEvent ev[8];
    drain(ev, 8);
    paint(1, 100, 40);

    configure(1, 20, 0, 100, 40);
    int n = drain(ev, 8);
    CHECK(n == 2);
    CHECK(is_expose(&ev[0], 1, 80, 0, 20, 40, 0));   // out from under window 2
    CHECK(is_expose(&ev[1], 0, 0, 0, 20, 40, 0));    // the root, uncovered
    CHECK(pattern_at(20, 0, 0, 0, 30, 40));          // copied
    CHECK(area_is(100, 0, 20, 40, 4));               // exposed, filled
    CHECK(area_is(50, 0, 50, 40, 2));                // window 2 untouched
    CHECK(area_is(0, 0, 20, 40, 0));

    // Under a window, coming out from under it: its old pixels are gone.
    configure(1, 0, 0, 100, 40);
    n = drain(ev, 8);
    CHECK(n == 2 && is_expose(&ev[0], 1, 30, 0, 20, 40, 0));
    CHECK(is_expose(&ev[1], 0, 100, 0, 20, 40, 0));
    CHECK(pattern_at(0, 0, 0, 0, 30, 40) && area_is(30, 0, 20, 40, 4));
    CHECK(info_mode() == 0x30);
}

// Off the screen's edge and back: what was off the screen is exposed; a
// window moved entirely off and back is exposed whole. Frame and client
// keep their own Exposes.
static void test_move_off_screen(void)
{
    start_gui();
    create((FcWindow){ .id = 1, .x = 600, .y = 10, .w = 80, .h = 30, .background = 4 });
    FcEvent ev[8];
    drain(ev, 8);
    paint(1, 40, 30);   // only its first 40 columns show

    configure(1, 500, 10, 80, 30);
    int n = drain(ev, 8);
    CHECK(n == 2 && is_expose(&ev[0], 1, 40, 0, 40, 30, 0));
    CHECK(is_expose(&ev[1], 0, 600, 10, 40, 30, 0));
    CHECK(pattern_at(500, 10, 0, 0, 40, 30) && area_is(540, 10, 40, 30, 4));

    configure(1, -32768, 10, 80, 30);   // an ordinary position: off the screen
    n = drain(ev, 8);
    CHECK(n == 1 && is_expose(&ev[0], 0, 500, 10, 80, 30, 0));
    CHECK(area_is(500, 10, 80, 30, 0));
    configure(1, 200, 10, 80, 30);
    n = drain(ev, 8);
    CHECK(n == 1 && is_expose(&ev[0], 1, 0, 0, 80, 30, 0));

    set_insets(1, (FcInsets){ .top = 10, .left = 2, .bottom = 2, .right = 2 });
    drain(ev, 8);
    configure(1, 590, 10, 80, 30);   // its right 30 columns go off the screen
    n = drain(ev, 8);
    CHECK(n == 1 && is_expose(&ev[0], 0, 200, 10, 80, 30, 0));
    configure(1, 570, 10, 80, 30);   // 20 of them come back: client, then frame
    n = drain(ev, 8);
    CHECK(n == 3 && is_expose(&ev[0], 1, 48, 0, 20, 18, 2));
    CHECK(ev[1].window == 1 && ev[1].part == FC_PART_FRAME && ev[2].expose.count == 0);
    CHECK(exposed_area(ev, n, 1, FC_PART_FRAME) == 20 * 30 - 20 * 18);
    CHECK(info_mode() == 0x30);
}

// A resize (with or without a move) exposes the whole window, both parts,
// refilled; the windows below get what it uncovered.
static void test_resize(void)
{
    start_gui();
    create((FcWindow){ .id = 1, .x = 10, .y = 10, .w = 100, .h = 60, .background = 4,
                       .insets = { .top = 10, .left = 2, .bottom = 2, .right = 2 } });
    FcEvent ev[8];
    drain(ev, 8);
    paint(1, 96, 48);

    configure(1, 10, 10, 60, 40);
    int n = drain(ev, 8);
    CHECK(n >= 3 && is_expose(&ev[0], 1, 0, 0, 56, 28, n - 3));
    CHECK(exposed_area(ev, n, 1, FC_PART_FRAME) == 60 * 40 - 56 * 28);
    CHECK(exposed_area(ev, n, 0, FC_PART_CLIENT) == 100 * 60 - 60 * 40);
    CHECK(ev[n - 1].window == 0 && ev[n - 1].expose.count == 0);
    CHECK(area_is(10, 10, 60, 40, 4) && area_is(70, 10, 40, 60, 0));

    configure(1, 300, 200, 200, 100);   // moved and grown
    n = drain(ev, 8);
    CHECK(is_expose(&ev[0], 1, 0, 0, 196, 88, n - 2) && ev[n - 1].window == 0);
    CHECK(is_expose(&ev[n - 1], 0, 10, 10, 60, 40, 0));
    CHECK(area_is(300, 200, 200, 100, 4) && area_is(10, 10, 60, 40, 0));
    CHECK(info_mode() == 0x30);
}

// Configure is dropped for the root, an unknown window, a 0 width or
// height, and outside GUI mode; the same geometry again does nothing.
static void test_configure_dropped(void)
{
    start_gui();
    create((FcWindow){ .id = 1, .x = 10, .y = 10, .w = 50, .h = 50, .background = 4 });
    FcEvent ev[8];
    drain(ev, 8);
    configure(0, 10, 10, 100, 100);
    configure(7, 10, 10, 100, 100);
    configure(1, 10, 10, 0, 50);
    configure(1, 10, 10, 50, 0);
    configure(1, 10, 10, 50, 50);
    CHECK(drain(ev, 8) == 0);
    CHECK(area_is(10, 10, 50, 50, 4) && screen_pixel(70, 70) == 0);

    switch_mode(FC_MODE_SINGLE, FC_RESOLUTION_640X480);
    configure(1, 0, 0, 10, 10);
    CHECK(info_mode() == 0x10);
}

// Set background (0x99): later fills use the new color, the root's too;
// nothing is filled or exposed at once; 255 leaves areas as they were; the
// root is black again on entering GUI mode; dropped for an unknown window
// and outside GUI mode.
static void set_background(uint16_t id, uint8_t color)
{
    uint8_t b[4];
    send(b, fc_set_background(b, sizeof b, id, color));
}

static void test_set_background(void)
{
    uint8_t b[4];
    CHECK(fc_set_background(b, sizeof b, 0x1234, 6) == 4);
    CHECK(b[0] == 0x99 && b[1] == 0x34 && b[2] == 0x12 && b[3] == 6);
    CHECK(fc_set_background(b, 3, 1, 6) == -1);

    start_gui();
    create((FcWindow){ .id = 1, .x = 0, .y = 0, .w = 100, .h = 100, .background = 2 });
    create((FcWindow){ .id = 2, .x = 50, .y = 50, .w = 100, .h = 100, .background = 3 });
    FcEvent ev[8];
    drain(ev, 8);
    set_background(0, 4);
    set_background(1, 5);
    CHECK(drain(ev, 8) == 0);                       // nothing exposed at once
    CHECK(screen_pixel(10, 10) == 2 && screen_pixel(200, 200) == 0);
    destroy(2);
    drain(ev, 8);
    CHECK(screen_pixel(60, 60) == 5);               // window 1's new color
    CHECK(screen_pixel(120, 120) == 4);             // the root's
    CHECK(screen_pixel(10, 10) == 2);               // not refilled

    create((FcWindow){ .id = 2, .x = 50, .y = 50, .w = 100, .h = 100, .background = 3 });
    drain(ev, 8);
    set_background(1, FC_BACKGROUND_NONE);
    set_background(0, FC_BACKGROUND_NONE);
    destroy(2);
    CHECK(drain(ev, 8) == 3);                       // still exposed, not filled
    CHECK(screen_pixel(60, 60) == 3 && screen_pixel(120, 120) == 3);

    set_background(77, 1);                          // unknown: dropped
    switch_mode(FC_MODE_SINGLE, FC_RESOLUTION_640X480);
    set_background(0, 6);                           // outside GUI mode: dropped
    switch_mode(FC_MODE_GUI, FC_RESOLUTION_640X480);
    drain(ev, 8);
    CHECK(screen_pixel(120, 120) == 0);             // the root is black again
    create((FcWindow){ .id = 2, .x = 50, .y = 50, .w = 100, .h = 100, .background = 3 });
    destroy(2);
    drain(ev, 8);
    CHECK(screen_pixel(120, 120) == 0);
}

int main(void)
{
    test_builders();
    test_enter_exposes_root();
    test_drawing_through_the_target();
    test_no_target_drops_drawing();
    test_set_target_outside_gui_mode();
    test_mode_switches();
    test_local_send();
    test_create_and_draw();
    test_stacking_and_clipping();
    test_destroy_exposes_below();
    test_destroy_drops_events();
    test_dropped_commands();
    test_frame_and_client();
    test_covered_frame();
    test_set_insets();
    test_set_insets_dropped();
    test_table_full();
    test_many_pieces_one_expose();
    test_exposes_never_lost();
    test_placement();
    test_placement_wraps();
    test_default_size();
    test_move_copies();
    test_move_covered();
    test_move_off_screen();
    test_resize();
    test_configure_dropped();
    test_set_background();
    comm_stop();
    output_stop();
    fb_free(&card);
    return check_exit_code();
}
