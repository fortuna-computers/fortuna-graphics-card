// GUI mode (section 17) through the test emulator: entering and leaving it
// with the mode switch, the root and its Expose, set target (0x94) and
// drawing through the target (task 17.2); the local command entry point
// the demo's built-in host uses (comm_local.h).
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

static void start_card(void)
{
    fb_free(&card);
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(comm_init(&card));
}

static void send(const uint8_t *bytes, int len)
{
    CHECK(len > 0);
    if (len > 0)
        comm_test_transfer(bytes, nullptr, (size_t)len);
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

// The events waiting, parsed (up to max); returns how many.
static int read_events(FcEvent *events, int max)
{
    uint8_t rx[64];
    read_stream(rx, sizeof rx);
    FcParser p;
    fc_parser_init(&p);
    int n = 0;
    for (size_t i = 0; i < sizeof rx && n < max; i++)
        if (fc_parser_feed(&p, rx[i], &events[n]))
            n++;
    return n;
}

// The info answer's mode byte. Events still queued are read and dropped
// first: the byte sent for the query clocks one event byte out, which
// send() throws away.
static uint8_t info_mode(void)
{
    FcEvent ev[4];
    read_events(ev, 4);
    uint8_t b[1];
    send(b, fc_info(b, sizeof b));
    CHECK(read_events(ev, 4) == 1 && ev[0].type == FC_EV_INFO);
    return (uint8_t)(ev[0].info.mode << 4 | ev[0].info.resolution);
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
    uint8_t b[8];
    CHECK(fc_mode_switch(b, sizeof b, FC_MODE_GUI, FC_RESOLUTION_320X240) == 2);
    CHECK(b[0] == 0x01 && b[1] == 0x32);
    CHECK(fc_set_target(b, sizeof b, 0x1234, FC_PART_FRAME) == 4);
    CHECK(b[0] == 0x94 && b[1] == 0x34 && b[2] == 0x12 && b[3] == 1);
    CHECK(fc_set_target(b, 3, 0, FC_PART_CLIENT) == -1);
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

int main(void)
{
    test_builders();
    test_enter_exposes_root();
    test_drawing_through_the_target();
    test_no_target_drops_drawing();
    test_set_target_outside_gui_mode();
    test_mode_switches();
    test_local_send();
    comm_stop();
    output_stop();
    fb_free(&card);
    return check_exit_code();
}
