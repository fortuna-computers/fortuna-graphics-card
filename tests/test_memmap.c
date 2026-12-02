// RAM map (task 5.3) on the test emulator: the pile of parts, the box
// overlay (RLE picture drawn on row copies), and Ctrl+Shift+F12 handled by
// the input core in graphics mode, terminal mode and the demo, with Core 0
// running on underneath.
#include "check.h"
#include "reference.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "demo/demo.h"
#include "fortuna_client.h"
#include "framebuffer/box_overlay.h"
#include "input/input.h"
#include "input/input_core.h"
#include "memmap/memmap.h"
#include "output/output.h"

#include <stdlib.h>
#include <string.h>

enum {
    KEY_A = 0x04,
    KEY_ENTER = 0x28,
    KEY_F12 = 0x45,
    KEY_DOWN = 0x51,
    KEY_LCTRL = 0xE0,
    KEY_LSHIFT = 0xE1,
    RED = 8,
    YELLOW = 14,
};

static Framebuffer card;

static void start_card(FbResolution resolution, bool double_buffer)
{
    demo_stop();
    fb_free(&card);
    CHECK(fb_set_mode(&card, resolution, double_buffer));
    CHECK(output_start(&card));
    CHECK(input_start(&card));
    CHECK(comm_init(&card));
    input_keyboard_connected(true);
}

static void run_card(void)
{
    comm_test_transfer(nullptr, nullptr, 0);
}

static void spi_send(const uint8_t *bytes, int len)
{
    CHECK(len > 0);
    if (len > 0)
        comm_test_transfer(bytes, nullptr, (size_t)len);
}

// Clocks idle bytes; returns how many event bytes came back.
static size_t receive_events(uint8_t *rx, size_t n)
{
    uint8_t idle[64];
    memset(idle, 0xFF, sizeof idle);
    run_card();
    comm_test_transfer(idle, rx, n < sizeof idle ? n : sizeof idle);
    size_t len = 0;
    while (len < n && rx[len] != 0xFF)
        len++;
    return len;
}

static void press_map_key(void)
{
    input_key(KEY_LCTRL, true);
    input_key(KEY_LSHIFT, true);
    input_key(KEY_F12, true);
    input_key(KEY_F12, false);
    input_key(KEY_LSHIFT, false);
    input_key(KEY_LCTRL, false);
    run_card();
}

static void press(uint8_t hid)
{
    input_key(hid, true);
    input_key(hid, false);
    run_card();
}

// What the screen shows: the shown buffer with the box overlay on top.
static Framebuffer screen;

static Framebuffer *capture(void)
{
    fb_free(&screen);
    CHECK(fb_init(&screen, card.width, card.height));
    for (int y = 0; y < card.height; y++) {
        uint8_t *row = screen.pixels + y * screen.stride;
        memcpy(row, fb_shown(&card) + y * card.stride, (size_t)card.stride);
        fb_box_overlay_row(&card, y, row);
    }
    return &screen;
}

static bool same_pixels(const Framebuffer *a, const uint8_t *b)
{
    return memcmp(a->pixels, b, (size_t)a->stride * a->height) == 0;
}

static void draw_stripes(void)
{
    for (int16_t x = 0; x < card.width; x += 8)
        fb_fill_rect(&card, x, 0, 4, (uint16_t)card.height, x % 16 == 0 ? RED : YELLOW);
}

// ---- the pile -----------------------------------------------------------------

static void test_parts_measured_heap(void)
{
    SysMemory m = { .total = 1000, .program = 100, .stacks = 50, .heap = 850, .heap_used = 700 };
    MemmapPart p[MEMMAP_PARTS];
    memmap_parts(&m, 300, 200, 150, p);
    CHECK(p[0].bytes == 100 && p[1].bytes == 50);   // program, stacks
    CHECK(p[2].bytes == 300);                       // framebuffer
    CHECK(p[3].bytes == 150 && p[5].bytes == 50);   // images+fonts, slots free
    CHECK(p[4].bytes == 200);                       // other heap: 700 - 300 - 200
    CHECK(p[6].bytes == 150);                       // free heap
    CHECK(p[5].color == 0 && p[6].color == 0);      // free memory: black, last
    uint32_t sum = 0;
    for (int i = 0; i < MEMMAP_PARTS; i++)
        sum += p[i].bytes;
    CHECK(sum == m.total);
}

static void test_parts_unmeasured_heap(void)
{
    // heap_used 0 (emulators): only the framebuffer and the arena count.
    SysMemory m = { .total = 1000, .program = 100, .stacks = 50, .heap = 850, .heap_used = 0 };
    MemmapPart p[MEMMAP_PARTS];
    memmap_parts(&m, 300, 200, 0, p);
    CHECK(p[3].bytes == 0 && p[5].bytes == 200);
    CHECK(p[4].bytes == 0);
    CHECK(p[6].bytes == 350);
    // More than the heap (an emulator in 640x480 double buffer): free is 0, not negative.
    memmap_parts(&m, 600, 400, 0, p);
    CHECK(p[6].bytes == 0);
}

// ---- the box overlay ----------------------------------------------------------

// Pictures that exercise the RLE: plain, no two neighboring bytes alike, and
// runs of many lengths cut by lone bytes.
enum { BOX_W = 280, BOX_H = 84 };

static uint8_t pattern_byte(int kind, int i)
{
    if (kind == 0)
        return 0x77;
    if (kind == 1)
        return (uint8_t)(((unsigned)i * 2654435761u) >> 13);
    int cycle = i % 231;
    return cycle % 21 == 20 ? (uint8_t)(cycle | 1) : 0x11;
}

static void paint_pattern(Framebuffer *strip, int top, void *context)
{
    int kind = *(const int *)context;
    for (int y = 0; y < strip->height; y++)
        for (int b = 0; b < strip->stride; b++)
            strip->pixels[y * strip->stride + b] = pattern_byte(kind, (top + y) * strip->stride + b);
}

static void test_box_overlay(void)
{
    start_card(FB_RES_640X480, false);
    int x0 = (640 - BOX_W) / 2 / 8 * 8, y0 = (480 - BOX_H) / 2;
    for (int kind = 0; kind < 3; kind++) {
        CHECK(fb_box_show(&card, BOX_W, BOX_H, paint_pattern, &kind));
        Framebuffer *s = capture();
        bool same = true;
        for (int y = 0; y < BOX_H; y++)
            for (int b = 0; b < BOX_W / 2; b++)
                same &= s->pixels[(y0 + y) * s->stride + x0 / 2 + b] == pattern_byte(kind, y * BOX_W / 2 + b);
        CHECK(same);
        CHECK(fb_get_pixel(s, (int16_t)(x0 - 1), (int16_t)y0) == 0);   // nothing outside
        CHECK(!fb_box_on_row(&card, y0 - 1) && fb_box_on_row(&card, y0));
    }
    fb_box_hide(&card);
    CHECK(!fb_box_shown(&card));
    int plain = 0;
    CHECK(!fb_box_show(&card, 100, 10, paint_pattern, &plain));   // not a multiple of 8
    CHECK(!fb_box_shown(&card));
}

// ---- the map ------------------------------------------------------------------

static void test_graphics(void)
{
    start_card(FB_RES_640X480, false);
    draw_stripes();
    size_t size = (size_t)card.stride * card.height;
    uint8_t *before = malloc(size);
    memcpy(before, fb_shown(&card), size);

    press_map_key();
    CHECK(memmap_is_open());
    CHECK(reference_match(capture(), "memmap_graphics"));
    CHECK(memcmp(fb_shown(&card), before, size) == 0);   // the pixels are untouched

    // The host gets Ctrl and Shift (pressed and released), never F12.
    uint8_t rx[64];
    size_t len = receive_events(rx, sizeof rx);
    CHECK(len == 24);   // four 6-byte key events
    for (size_t i = 0; i + 5 < len; i += 6)
        CHECK(rx[i + 4] != KEY_F12);

    // Core 0 keeps running: a host command draws under the map.
    uint8_t buf[8];
    spi_send(buf, fc_clear(buf, sizeof buf, 0));
    run_card();
    CHECK(fb_get_pixel(&card, 0, 0) == 0);
    CHECK(memmap_is_open());

    // A mode switch: the map stays, centred on the new screen.
    spi_send(buf, fc_mode_switch(buf, sizeof buf, FC_MODE_SINGLE, FC_RESOLUTION_320X240));
    run_card();
    CHECK(card.width == 320 && memmap_is_open());
    draw_stripes();
    CHECK(reference_match(capture(), "memmap_320x240"));

    // Any key press closes it; the key, press and release, isn't passed on.
    press(KEY_A);
    CHECK(!memmap_is_open());
    CHECK(!fb_box_shown(&card));
    CHECK(receive_events(rx, sizeof rx) == 0);
    press(KEY_A);   // the next one goes to the host again
    CHECK(receive_events(rx, sizeof rx) == 12 && rx[4] == KEY_A);
    free(before);
}

static void test_double_buffer(void)
{
    start_card(FB_RES_640X480, true);
    press_map_key();
    CHECK(memmap_is_open());
    // Swaps go on; the map shows over whichever buffer is on screen.
    fb_fill_rect(&card, 0, 0, 10, 10, RED);
    uint8_t buf[4];
    spi_send(buf, fc_swap(buf, sizeof buf));
    run_card();
    output_frame();
    run_card();
    CHECK(fb_get_pixel(capture(), 0, 0) == RED);
    CHECK(fb_box_on_row(&card, 240));
    press(KEY_A);
    CHECK(!memmap_is_open());
}

static void test_terminal_mode(void)
{
    start_card(FB_RES_640X480, false);
    CHECK(comm_start_terminal());
    uint8_t reply[64];
    while (comm_test_uart_take(reply, sizeof reply) > 0) {
    }
    press_map_key();
    CHECK(memmap_is_open());

    // The terminal goes on underneath; keys pressed while open aren't typed.
    size_t size = (size_t)card.stride * card.height;
    uint8_t *before = malloc(size);
    memcpy(before, fb_shown(&card), size);
    comm_test_uart_send((const uint8_t *)"hello", 5);
    CHECK(memcmp(fb_shown(&card), before, size) != 0);
    press(KEY_A);
    CHECK(!memmap_is_open());
    CHECK(comm_test_uart_take(reply, sizeof reply) == 0);
    free(before);
}

// One demo frame and one VSync.
static void run_frames(int n)
{
    for (int i = 0; i < n; i++) {
        comm_poll();
        output_frame();
    }
}

static void test_demo(void)
{
    start_card(FB_RES_640X480, false);
    uint8_t cmd[1];
    spi_send(cmd, fc_demo(cmd, sizeof cmd));
    run_frames(3);
    press(KEY_DOWN);   // from the last menu item round to the first: the plasma
    run_frames(3);
    press(KEY_ENTER);
    run_frames(5);
    CHECK(card.resolution == FB_RES_320X240 && fb_is_double(&card));

    press_map_key();
    CHECK(memmap_is_open());
    // The demo keeps running under the map: the plasma moves.
    size_t size = (size_t)card.stride * card.height;
    uint8_t *frame = malloc(size);
    memcpy(frame, capture()->pixels, size);
    run_frames(5);
    CHECK(!same_pixels(capture(), frame));
    CHECK(memmap_is_open());
    press(KEY_A);
    CHECK(!memmap_is_open());
    CHECK(card.resolution == FB_RES_320X240);   // the A didn't reach the demo
    free(frame);
    demo_stop();
}

int main(void)
{
    test_parts_measured_heap();
    test_parts_unmeasured_heap();
    test_box_overlay();
    test_graphics();
    test_double_buffer();
    test_terminal_mode();
    test_demo();
    return check_exit_code();
}
