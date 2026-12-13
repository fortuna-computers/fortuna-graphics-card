// Protocol version 5 through the test emulator: double-buffered windows
// (0x9B), window swaps (0x9C), "frame shown" events (0x9D, event 11) and
// scroll (0x2E) in GUI mode.
#include "check.h"

#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"
#include "gui/windows.h"
#include "images/fvb.h"
#include "output/output.h"

#include <stdlib.h>
#include <string.h>

static Framebuffer card;

enum { MAX_GOT = 512 };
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

static void send(const uint8_t *bytes, int len)
{
    static uint8_t rx[4096];
    CHECK(len > 0 && len <= (int)sizeof rx);
    if (len > 0 && len <= (int)sizeof rx) {
        comm_test_transfer(bytes, rx, (size_t)len);
        collect(rx, (size_t)len);
    }
}

// Every event waiting and collected so far (up to max); returns how many.
static int drain(FcEvent *events, int max)
{
    uint8_t tx[64], rx[64];
    memset(tx, 0xFF, sizeof tx);
    bool idle = false;
    while (!idle) {
        comm_test_transfer(tx, rx, sizeof rx);
        collect(rx, sizeof rx);
        idle = true;
        for (size_t i = 0; i < sizeof rx; i++)
            idle &= rx[i] == 0xFF;
    }
    int n = got_n < max ? got_n : max;
    memcpy(events, got, (size_t)n * sizeof *events);
    got_n = 0;
    return n;
}

static void forget_events(void)
{
    FcEvent ev[MAX_GOT];
    drain(ev, MAX_GOT);
}

// One VSync, then the card runs what waited for it.
static void vsync(void)
{
    output_frame();
    uint8_t idle = 0xFF;
    send(&idle, 1);
}

static void start(FcMode mode, FcResolution resolution)
{
    fb_free(&card);
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(comm_init(&card));
    fc_parser_init(&stream);
    got_n = 0;
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, mode, resolution));
    forget_events();
}

static void start_gui(void)
{
    start(FC_MODE_GUI, FC_RESOLUTION_640X480);
}

static void create(uint16_t id, int x, int y, int w, int h, uint8_t background, FcInsets insets)
{
    FcWindow win = { .id = id, .x = (int16_t)x, .y = (int16_t)y, .w = (uint16_t)w,
                     .h = (uint16_t)h, .background = background, .insets = insets };
    uint8_t b[24];
    send(b, fc_create_window(b, sizeof b, &win));
}

static void double_buffer(uint16_t id, bool on)
{
    uint8_t b[4];
    send(b, fc_double_buffer(b, sizeof b, id, on));
}

static void swap_window(uint16_t id)
{
    uint8_t b[3];
    send(b, fc_swap_window(b, sizeof b, id));
}

static void frame_events(uint16_t id, bool on)
{
    uint8_t b[4];
    send(b, fc_frame_events(b, sizeof b, id, on));
}

static void set_target(uint16_t id, FcPart part)
{
    uint8_t b[4];
    send(b, fc_set_target(b, sizeof b, id, part));
}

static void set_clip(int x, int y, int w, int h)
{
    uint8_t b[9];
    send(b, fc_set_clip(b, sizeof b, (int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h));
}

static void rect(int x, int y, int w, int h, uint8_t color)
{
    uint8_t b[12];
    send(b, fc_rect(b, sizeof b, (int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h, color, true));
}

static void clear(uint8_t color)
{
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, color));
}

static void scroll(int dx, int dy, uint8_t color)
{
    uint8_t b[6];
    send(b, fc_scroll(b, sizeof b, (int16_t)dx, (int16_t)dy, color));
}

static void configure(uint16_t id, int x, int y, int w, int h)
{
    uint8_t b[11];
    send(b, fc_configure_window(b, sizeof b, id, (int16_t)x, (int16_t)y, (uint16_t)w,
                                (uint16_t)h));
}

static FcInfo info(void)
{
    forget_events();
    uint8_t b[1];
    send(b, fc_info(b, sizeof b));
    FcEvent ev[4];
    int n = drain(ev, 4);
    CHECK(n == 1 && ev[0].type == FC_EV_INFO);
    return ev[0].info;
}

static uint8_t px(int x, int y)
{
    return fb_get_pixel(&card, (int16_t)x, (int16_t)y);
}

static bool area_is(int x, int y, int w, int h, uint8_t color)
{
    for (int v = y; v < y + h; v++)
        for (int u = x; u < x + w; u++)
            if (px(u, v) != color)
                return false;
    return true;
}

static bool is_expose(const FcEvent *ev, uint16_t window, FcPart part, int x, int y, int w,
                      int h, int count)
{
    return ev->type == FC_EV_EXPOSE && ev->window == window && ev->part == part
           && ev->expose.x == x && ev->expose.y == y && ev->expose.w == w && ev->expose.h == h
           && ev->expose.count == count;
}

static int count_type(const FcEvent *ev, int n, FcEventType type, uint16_t window)
{
    int k = 0;
    for (int i = 0; i < n; i++)
        k += ev[i].type == type && ev[i].window == window;
    return k;
}

// Exposes of window's client area among n events.
static int client_exposes(const FcEvent *ev, int n, uint16_t window)
{
    int k = 0;
    for (int i = 0; i < n; i++)
        k += ev[i].type == FC_EV_EXPOSE && ev[i].window == window && ev[i].part == FC_PART_CLIENT;
    return k;
}

static const FcInsets FRAME = { .top = 10, .left = 2, .bottom = 2, .right = 2 };

// Window 1: 104x92 at (100, 100), a 100x80 client area at (102, 110),
// background 3, double-buffered, its Exposes read.
static void buffered_window(void)
{
    start_gui();
    create(1, 100, 100, 104, 92, 3, FRAME);
    double_buffer(1, true);
    forget_events();
}

// ---- Tests -----------------------------------------------------------------------

static void test_builders(void)
{
    uint8_t b[8];
    CHECK(fc_double_buffer(b, sizeof b, 0x0102, true) == 4 && b[0] == 0x9B && b[1] == 2
          && b[2] == 1 && b[3] == 1);
    CHECK(fc_double_buffer(b, sizeof b, 7, false) == 4 && b[3] == 0);
    CHECK(fc_swap_window(b, sizeof b, 0x0304) == 3 && b[0] == 0x9C && b[1] == 4 && b[2] == 3);
    CHECK(fc_frame_events(b, sizeof b, 0, true) == 4 && b[0] == 0x9D && b[1] == 0 && b[2] == 0
          && b[3] == 1);
    CHECK(fc_swap_window(b, 2, 1) == -1);

    // The parser: a frame-shown event.
    FcParser p;
    fc_parser_init(&p);
    const uint8_t e[6] = { 11, 0, 5, 0, 0x34, 0x12 };
    FcEvent ev;
    for (int i = 0; i < 5; i++)
        CHECK(!fc_parser_feed(&p, e[i], &ev));
    CHECK(fc_parser_feed(&p, e[5], &ev));
    CHECK(ev.type == FC_EV_FRAME_SHOWN && ev.window == 5 && ev.frame_shown.vsync == 0x1234);
}

static void test_info(void)
{
    start_gui();
    FcInfo i = info();
    CHECK(i.protocol_version >= 5);
    CHECK(i.window_double_buffer);
}

// Turning it on: the screen doesn't change, one Expose of the whole client
// area asks for a first frame, the memory comes from the slot arena.
static void test_turn_on(void)
{
    start_gui();
    create(1, 100, 100, 104, 92, 3, FRAME);
    forget_events();
    set_target(1, FC_PART_CLIENT);
    rect(10, 10, 20, 20, 9);
    uint32_t before = info().available_memory;
    double_buffer(1, true);
    FcEvent ev[8];
    int n = drain(ev, 8);
    CHECK(n == 1 && is_expose(&ev[0], 1, FC_PART_CLIENT, 0, 0, 100, 80, 0));
    CHECK(px(112, 120) == 9 && px(140, 140) == 3);
    uint32_t after = info().available_memory;
    CHECK(before - after >= 2 * 50 * 80 && before - after < 2 * 50 * 80 + 64);

    // Again: nothing.
    double_buffer(1, true);
    CHECK(drain(ev, 8) == 0);
    CHECK(info().available_memory == after);
}

// Drawing into the client goes to the back buffer; the swap shows it at the
// next VSync and the commands after it wait for that VSync.
static void test_draw_and_swap(void)
{
    buffered_window();
    set_target(1, FC_PART_CLIENT);
    clear(5);
    rect(0, 0, 10, 10, 6);
    CHECK(area_is(102, 110, 100, 80, 3));   // nothing on screen yet
    uint8_t b[32];
    int len = fc_swap_window(b, sizeof b, 1);
    len += fc_rect(b + len, sizeof b - (size_t)len, 0, 0, 10, 10, 7, true);
    send(b, len);
    CHECK(area_is(102, 110, 100, 80, 3));   // waiting for the VSync
    vsync();
    CHECK(area_is(102, 110, 10, 10, 6) && area_is(112, 120, 90, 70, 5));
    // The rectangle after the swap went into the new back buffer, which held
    // the frame before last (the first one: the screen when turned on).
    rect(20, 20, 5, 5, 8);
    swap_window(1);
    vsync();
    CHECK(area_is(102, 110, 10, 10, 7) && area_is(122, 130, 5, 5, 8));
    CHECK(px(150, 150) == 3);   // that buffer never got the clear
    // The frame part is drawn on screen as usual.
    set_target(1, FC_PART_FRAME);
    rect(0, 0, 104, 10, 12);
    CHECK(area_is(100, 100, 104, 10, 12));
}

// Odd client positions copy with a nibble shift: the same picture.
static void test_odd_position(void)
{
    start_gui();
    create(1, 101, 100, 33, 21, 255, (FcInsets){});
    double_buffer(1, true);
    set_target(1, FC_PART_CLIENT);
    for (int x = 0; x < 33; x++)
        rect(x, 0, 1, 21, (uint8_t)(x % 16));
    swap_window(1);
    vsync();
    bool right = true;
    for (int x = 0; x < 33; x++)
        right &= area_is(101 + x, 100, 1, 21, (uint8_t)(x % 16));
    CHECK(right);
    CHECK(px(100, 100) == 0 && px(134, 100) == 0);
}

// Moves, raises and windows closing above: the card repaints the client
// area from the front buffer, no Expose for it; the frame still gets them.
static void test_repaint_from_front(void)
{
    buffered_window();
    set_target(1, FC_PART_CLIENT);
    clear(5);
    swap_window(1);
    vsync();
    create(2, 150, 150, 100, 100, 4, (FcInsets){});
    forget_events();
    CHECK(px(160, 160) == 4);
    clear(6);   // the back buffer: no change on screen
    FcEvent ev[16];
    // Window 2 closes: what it covered of window 1 comes back from the front.
    uint8_t b[4];
    send(b, fc_destroy_window(b, sizeof b, 2));
    int n = drain(ev, 16);
    CHECK(client_exposes(ev, n, 1) == 0);
    CHECK(count_type(ev, n, FC_EV_EXPOSE, 1) == 2);   // the frame's right and bottom borders
    CHECK(area_is(150, 150, 52, 40, 5));
    // A move: the whole client area shows the front buffer at the new place.
    configure(1, 300, 50, 104, 92);
    n = drain(ev, 16);
    CHECK(count_type(ev, n, FC_EV_EXPOSE, 1) == 0);   // all of it showed and still shows
    CHECK(area_is(302, 60, 100, 80, 5));
    // Off the screen and back: nothing lost.
    configure(1, -60, 50, 104, 92);
    configure(1, 10, 50, 104, 92);
    n = drain(ev, 16);
    CHECK(client_exposes(ev, n, 1) == 0);
    CHECK(count_type(ev, n, FC_EV_EXPOSE, 1) >= 1);   // the frame
    CHECK(area_is(12, 60, 100, 80, 5));
    // A raise: window 3 covered part of it.
    create(3, 50, 50, 50, 50, 2, (FcInsets){});
    send(b, fc_set_focus(b, sizeof b, 1));
    n = drain(ev, 16);
    CHECK(area_is(12, 60, 100, 80, 5));
    CHECK(client_exposes(ev, n, 1) == 0);
}

// A resize makes both buffers again: filled with the background, one
// Expose of the whole client area. Insets that keep the client's size keep
// the buffers.
static void test_resize(void)
{
    buffered_window();
    set_target(1, FC_PART_CLIENT);
    clear(5);
    swap_window(1);
    vsync();
    configure(1, 100, 100, 124, 102);
    FcEvent ev[16];
    int n = drain(ev, 16);
    CHECK(n >= 1 && is_expose(&ev[0], 1, FC_PART_CLIENT, 0, 0, 120, 90, n - 1));
    CHECK(area_is(102, 110, 120, 90, 3));
    // The clip and target survive; drawing reaches the new back buffer.
    clear(9);
    swap_window(1);
    vsync();
    CHECK(area_is(102, 110, 120, 90, 9));
    // Insets with the same client size: kept.
    uint8_t b[16];
    send(b, fc_set_insets(b, sizeof b, 1, (FcInsets){ .top = 2, .left = 2, .bottom = 10,
                                                      .right = 2 }));
    n = drain(ev, 16);
    CHECK(count_type(ev, n, FC_EV_EXPOSE, 1) >= 1);
    for (int i = 0; i < n; i++)
        CHECK(!(ev[i].type == FC_EV_EXPOSE && ev[i].part == FC_PART_CLIENT));
    CHECK(area_is(102, 102, 120, 90, 9));
}

// The clip rectangle (0x9A) clips the back buffer; set target clears it.
static void test_clip(void)
{
    buffered_window();
    set_target(1, FC_PART_CLIENT);
    clear(0);
    set_clip(10, 10, 20, 20);
    clear(7);
    rect(-5, -5, 200, 200, 8);   // the clip holds
    set_clip(90, 70, 50, 50);
    clear(4);   // only the part inside the client
    set_target(1, FC_PART_CLIENT);
    rect(0, 0, 5, 5, 2);
    swap_window(1);
    vsync();
    CHECK(area_is(112, 120, 20, 20, 8));
    CHECK(area_is(192, 180, 10, 10, 4));
    CHECK(area_is(102, 110, 5, 5, 2));
    CHECK(px(108, 116) == 0 && px(133, 141) == 0);
}

// Not enough memory: the window stays single-buffered. A resize that no
// longer fits makes it single-buffered.
static void test_out_of_memory(void)
{
    start_gui();
    create(1, 0, 0, 640, 480, 3, (FcInsets){});
    create(2, 0, 0, 640, 480, 4, (FcInsets){});
    forget_events();
    double_buffer(1, true);
    CHECK(gui_has_double_buffer(1));
    uint32_t left = info().available_memory;
    double_buffer(2, true);
    FcEvent ev[16];
    CHECK(drain(ev, 16) == 0);
    CHECK(!gui_has_double_buffer(2));
    CHECK(info().available_memory == left);
    // Drawing into window 2 goes to the screen.
    set_target(2, FC_PART_CLIENT);
    rect(0, 0, 10, 10, 9);
    CHECK(area_is(0, 0, 10, 10, 9));

    // Window 1 back to 200x100: its buffers fit with window 2's.
    configure(1, 0, 0, 200, 100);
    double_buffer(2, false);   // was off already: nothing
    double_buffer(1, false);
    CHECK(!gui_has_double_buffer(1));
    configure(2, 10, 10, 400, 400);
    double_buffer(2, true);
    double_buffer(1, true);
    CHECK(gui_has_double_buffer(1) && gui_has_double_buffer(2));
    forget_events();
    // Growing window 1 past what is left: single-buffered, exposed as usual.
    configure(1, 0, 0, 640, 480);
    CHECK(!gui_has_double_buffer(1));
    int n = drain(ev, 16);
    CHECK(n >= 1 && ev[0].type == FC_EV_EXPOSE && ev[0].window == 1);
}

// Off, destroy and mode switches give the memory back.
static void test_memory_back(void)
{
    start_gui();
    uint32_t start_free = info().available_memory;
    create(1, 10, 10, 300, 200, 3, (FcInsets){});
    double_buffer(1, true);
    CHECK(info().available_memory < start_free);
    double_buffer(1, false);
    CHECK(info().available_memory == start_free);
    CHECK(px(50, 50) == 3);   // the screen keeps its picture
    double_buffer(1, true);
    uint8_t b[4];
    send(b, fc_destroy_window(b, sizeof b, 1));
    CHECK(info().available_memory == start_free);
    create(2, 10, 10, 100, 100, 3, (FcInsets){});
    double_buffer(2, true);
    double_buffer(0, true);   // the root too
    CHECK(gui_has_double_buffer(0));
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_GUI, FC_RESOLUTION_640X480));
    CHECK(info().available_memory == start_free);
}

// An empty client area takes no memory until a resize gives it one.
static void test_empty_client(void)
{
    start_gui();
    create(1, 10, 10, 20, 10, 3, (FcInsets){ .top = 10 });
    forget_events();
    uint32_t free_before = info().available_memory;
    double_buffer(1, true);
    CHECK(gui_has_double_buffer(1));
    CHECK(info().available_memory == free_before);
    swap_window(1);
    vsync();
    configure(1, 10, 10, 20, 30);
    FcEvent ev[8];
    int n = drain(ev, 8);
    CHECK(n >= 1 && is_expose(&ev[0], 1, FC_PART_CLIENT, 0, 0, 20, 20, n - 1));
    CHECK(info().available_memory < free_before);
}

// Defragment moves the buffers; drawing and swaps follow them.
static void test_defragment(void)
{
    start_gui();
    static uint8_t fvb[FVB_HEADER_SIZE + 2000];
    static uint8_t pixels[40 * 100];
    fvb_header hd = { .version = FVB_VERSION, .width = 40, .height = 100,
                      .transparent = 255, .format = FVB_RAW };
    fvb_write_header(&hd, fvb);
    fvb_pack_raw(pixels, 40, 100, fvb + FVB_HEADER_SIZE);
    size_t size = FVB_HEADER_SIZE + fvb_raw_size(40, 100);
    uint8_t *b = malloc(size + 16);
    send(b, fc_upload_image(b, size + 16, 1, fvb, (uint32_t)size));
    create(1, 100, 100, 104, 92, 3, FRAME);
    double_buffer(1, true);
    send(b, fc_delete_image(b, 3, 1));
    send(b, fc_defragment(b, 1));
    send(b, fc_echo(b, 2, 0));   // the defragment runs on the next pass
    set_target(1, FC_PART_CLIENT);
    clear(11);
    swap_window(1);
    vsync();
    CHECK(area_is(102, 110, 100, 80, 11));
    free(b);
}

// Frame events: graphics mode (window 0, 0x2C, single and double buffer)
// and GUI mode (0x9C), with the VSync count.
static void test_frame_events_graphics(void)
{
    start(FC_MODE_DOUBLE, FC_RESOLUTION_320X240);
    uint8_t b[4];
    send(b, fc_swap(b, sizeof b));
    vsync();
    FcEvent ev[8];
    CHECK(drain(ev, 8) == 0);   // off by default
    frame_events(0, true);
    send(b, fc_swap(b, sizeof b));
    vsync();
    int n = drain(ev, 8);
    CHECK(n == 1 && ev[0].type == FC_EV_FRAME_SHOWN && ev[0].window == 0);
    uint16_t first = ev[0].frame_shown.vsync;
    CHECK(first == (uint16_t)output_vsync_count());
    // Two VSyncs pass before the next swap: the count says so.
    output_frame();
    send(b, fc_swap(b, sizeof b));
    vsync();
    n = drain(ev, 8);
    CHECK(n == 1 && ev[0].frame_shown.vsync == (uint16_t)(first + 2));
    frame_events(3, true);   // no windows outside GUI mode: dropped
    // Kept across a mode switch, single buffer too.
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    forget_events();
    send(b, fc_swap(b, sizeof b));
    vsync();
    n = drain(ev, 8);
    CHECK(n == 1 && ev[0].type == FC_EV_FRAME_SHOWN && ev[0].window == 0);
    frame_events(0, false);
    send(b, fc_swap(b, sizeof b));
    vsync();
    CHECK(drain(ev, 8) == 0);
}

static void test_frame_events_gui(void)
{
    buffered_window();
    create(2, 300, 300, 50, 50, 4, (FcInsets){});   // single-buffered
    frame_events(1, true);
    frame_events(2, true);
    frame_events(9, true);   // no such window: dropped
    forget_events();
    swap_window(1);
    FcEvent ev[8];
    CHECK(drain(ev, 8) == 0);   // not before the VSync
    vsync();
    int n = drain(ev, 8);
    CHECK(n == 1 && ev[0].type == FC_EV_FRAME_SHOWN && ev[0].window == 1
          && ev[0].frame_shown.vsync == (uint16_t)output_vsync_count());
    // A single-buffered window's swap only waits, and reports it too.
    swap_window(2);
    vsync();
    n = drain(ev, 8);
    CHECK(n == 1 && ev[0].type == FC_EV_FRAME_SHOWN && ev[0].window == 2);
    // 0x2C in GUI mode: a wait, no event.
    uint8_t b[4];
    send(b, fc_swap(b, sizeof b));
    vsync();
    CHECK(drain(ev, 8) == 0);
    // Destroyed with its event still queued: the event goes too.
    uint8_t c[8];
    int len = fc_swap_window(c, sizeof c, 2);
    len += fc_destroy_window(c + len, sizeof c - (size_t)len, 2);
    send(c, len);   // the destroy waits behind the swap
    vsync();
    n = drain(ev, 8);
    CHECK(count_type(ev, n, FC_EV_FRAME_SHOWN, 2) == 0);
}

// Swap window dropped: outside GUI mode, unknown window (no wait).
static void test_swap_dropped(void)
{
    start(FC_MODE_SINGLE, FC_RESOLUTION_640X480);
    uint8_t b[32];
    int len = fc_swap_window(b, sizeof b, 0);
    len += fc_rect(b + len, sizeof b - (size_t)len, 0, 0, 4, 4, 9, true);
    send(b, len);
    CHECK(px(0, 0) == 9);   // no wait
    start_gui();
    len = fc_swap_window(b, sizeof b, 5);
    len += fc_rect(b + len, sizeof b - (size_t)len, 0, 0, 4, 4, 9, true);
    send(b, len);
    CHECK(px(0, 0) == 9);
    // 0x9B dropped outside GUI mode and for an unknown window.
    double_buffer(5, true);
    CHECK(!gui_has_double_buffer(5));
}

// ---- Scroll in GUI mode -----------------------------------------------------------

// A pattern in a single-buffered client area: column x has color x % 16.
static void stripes(uint16_t id, int w, int h)
{
    set_target(id, FC_PART_CLIENT);
    for (int x = 0; x < w; x++)
        rect(x, 0, 1, h, (uint8_t)(x % 16));
}

static void test_scroll_on_screen(void)
{
    start_gui();
    create(1, 100, 100, 104, 92, 255, FRAME);   // client 100x80 at (102, 110)
    stripes(1, 100, 80);
    forget_events();
    // Left by 3: column x shows what column x + 3 had; the last 3 get 14.
    scroll(3, 0, 14);
    FcEvent ev[16];
    CHECK(drain(ev, 16) == 0);
    bool right = true;
    for (int x = 0; x < 97; x++)
        right &= area_is(102 + x, 110, 1, 80, (uint8_t)((x + 3) % 16));
    CHECK(right);
    CHECK(area_is(199, 110, 3, 80, 14));
    // Outside the client: untouched (frame, root).
    CHECK(px(101, 150) == 0 && px(202, 150) == 0 && px(150, 105) == 0);

    // Up by 10 with window 2 covering part of the client: what came from
    // under window 2 is filled and exposed, what window 2 covers stays.
    create(2, 150, 150, 30, 20, 4, (FcInsets){});   // covers client rows 40-59, cols 48-77
    stripes(1, 100, 80);
    forget_events();
    scroll(0, 10, 13);
    int n = drain(ev, 16);
    CHECK(area_is(150, 150, 30, 20, 4));
    // Rows 30-39 of columns 48-77 came from rows 40-49 under window 2.
    CHECK(area_is(150, 140, 30, 10, 13));
    CHECK(px(149, 140) == 47 % 16 && px(180, 140) == 78 % 16);
    // The bottom strip came from outside: filled, not exposed.
    CHECK(area_is(102, 180, 100, 10, 13));
    // Rows 60-69 came from rows 70-79: copied.
    CHECK(px(160, 170) == 58 % 16);
    CHECK(n == 1 && is_expose(&ev[0], 1, FC_PART_CLIENT, 48, 30, 30, 10, 0));
}

static void test_scroll_clip(void)
{
    start_gui();
    create(1, 100, 100, 104, 92, 255, FRAME);
    stripes(1, 100, 80);
    forget_events();
    set_clip(10, 10, 20, 20);
    scroll(-5, 0, 15);   // right by 5, inside the clip only
    CHECK(area_is(112, 120, 5, 20, 15));
    CHECK(px(117, 120) == 10 && px(131, 125) == 24 % 16);
    CHECK(px(132, 125) == 30 % 16 && px(111, 125) == 9);   // outside the clip
    CHECK(px(117, 119) == 15 % 16);
    FcEvent ev[4];
    CHECK(drain(ev, 4) == 0);
}

// A window partly off the screen: what comes from off the screen is exposed.
static void test_scroll_off_screen(void)
{
    start_gui();
    create(1, 600, 100, 100, 50, 255, (FcInsets){});   // client x 0-39 shows
    stripes(1, 100, 50);
    forget_events();
    scroll(10, 0, 12);
    FcEvent ev[4];
    int n = drain(ev, 4);
    CHECK(area_is(630, 100, 10, 50, 12));
    CHECK(px(600, 120) == 10);
    CHECK(n == 1 && is_expose(&ev[0], 1, FC_PART_CLIENT, 30, 0, 10, 50, 0));
}

static void test_scroll_back_buffer(void)
{
    buffered_window();
    create(2, 150, 150, 30, 20, 4, (FcInsets){});   // covers part of the client
    set_target(1, FC_PART_CLIENT);
    for (int y = 0; y < 80; y++)
        rect(0, y, 100, 1, (uint8_t)(y % 16));
    forget_events();
    scroll(0, 10, 13);
    FcEvent ev[8];
    CHECK(drain(ev, 8) == 0);   // the back buffer knows everything
    CHECK(area_is(102, 110, 48, 40, 3));   // the screen waits for the swap
    swap_window(1);
    vsync();
    bool right = true;
    for (int y = 0; y < 70; y++)
        right &= area_is(102, 110 + y, 48, 1, (uint8_t)((y + 10) % 16));
    CHECK(right);
    CHECK(area_is(102, 180, 100, 10, 13));
    // What window 2 covered is in the front buffer too.
    uint8_t b[4];
    send(b, fc_destroy_window(b, sizeof b, 2));
    CHECK(area_is(150, 145, 30, 1, (uint8_t)(45 % 16)));
    CHECK(drain(ev, 8) == 0);
}

// Scroll without a target is dropped; a covered target does nothing.
static void test_scroll_dropped(void)
{
    start_gui();
    set_target(5, FC_PART_CLIENT);   // no such window: no target
    scroll(0, 1, 7);
    CHECK(area_is(0, 0, 640, 480, 0));
    create(1, 0, 0, 640, 480, 2, (FcInsets){});
    set_target(0, FC_PART_CLIENT);   // the root, all covered
    scroll(0, 1, 7);
    CHECK(area_is(0, 0, 640, 480, 2));
    FcEvent ev[4];
    drain(ev, 4);
}

int main(void)
{
    test_builders();
    test_info();
    test_turn_on();
    test_draw_and_swap();
    test_odd_position();
    test_repaint_from_front();
    test_resize();
    test_clip();
    test_out_of_memory();
    test_memory_back();
    test_empty_client();
    test_defragment();
    test_frame_events_graphics();
    test_frame_events_gui();
    test_swap_dropped();
    test_scroll_on_screen();
    test_scroll_clip();
    test_scroll_off_screen();
    test_scroll_back_buffer();
    test_scroll_dropped();
    comm_stop();
    output_stop();
    fb_free(&card);
    return check_exit_code();
}
