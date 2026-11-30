// RAM map (task 5.3) on the test emulator: the pile of parts, Ctrl+Shift+F12
// in graphics mode (single and double buffer, 320x240) and in terminal mode,
// the card standing still while the map is open, and the pixels restored.
#include "check.h"
#include "reference.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "demo/demo.h"
#include "fortuna_client.h"
#include "framebuffer/slot_memory.h"
#include "input/input.h"
#include "input/input_core.h"
#include "memmap/memmap.h"
#include "output/output.h"

#include <stdio.h>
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

static uint8_t *copy_shown(void)
{
    size_t size = (size_t)card.stride * card.height;
    uint8_t *copy = malloc(size);
    memcpy(copy, fb_shown(&card), size);
    return copy;
}

static bool shown_equals(const uint8_t *copy)
{
    return memcmp(copy, fb_shown(&card), (size_t)card.stride * card.height) == 0;
}

// A picture under the box, so restoring it shows.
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
    memmap_parts(&m, 300, 200, 50, p);
    CHECK(p[0].bytes == 100 && p[1].bytes == 50);   // program, stacks
    CHECK(p[2].bytes == 300);                       // framebuffer
    CHECK(p[3].bytes == 150 && p[5].bytes == 50);   // images+fonts, slots free
    CHECK(p[4].bytes == 200);                       // other heap: 700 - 300 - 200
    CHECK(p[5].color == 0 && p[6].color == 0);      // free memory: black, last
    CHECK(p[6].bytes == 150);                       // free heap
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
    memmap_parts(&m, 300, 200, 200, p);
    CHECK(p[3].bytes == 0 && p[5].bytes == 200);
    CHECK(p[4].bytes == 0);
    CHECK(p[6].bytes == 350);
    // More than the heap (an emulator in 640x480 double buffer): free is 0, not negative.
    memmap_parts(&m, 600, 400, 400, p);
    CHECK(p[6].bytes == 0);
}

static void test_is_key(void)
{
    InputEvent ev = { .type = INPUT_KEY, .pressed = true, .hid = KEY_F12,
                      .modifiers = INPUT_MOD_CTRL | INPUT_MOD_SHIFT };
    CHECK(memmap_is_key(&ev));
    ev.modifiers = INPUT_MOD_CTRL;   // the setup menu's key
    CHECK(!memmap_is_key(&ev));
    ev.modifiers = INPUT_MOD_CTRL | INPUT_MOD_SHIFT;
    ev.pressed = false;
    CHECK(!memmap_is_key(&ev));
}

// ---- graphics mode ------------------------------------------------------------

static void test_graphics_open_and_close(void)
{
    start_card(FB_RES_640X480, false);
    draw_stripes();
    uint8_t *before = copy_shown();

    press_map_key();
    CHECK(memmap_is_open());
    CHECK(reference_match(&card, "memmap_graphics"));

    // The F12 press never reaches the host, only the modifiers it saw
    // before the map opened (their releases come while it is open).
    uint8_t rx[64];
    size_t len = receive_events(rx, sizeof rx);
    const uint8_t expected[] = { 0x12, KEY_LCTRL, 0x00, 0x13, KEY_LSHIFT, 0x00 };
    CHECK(len == sizeof expected && memcmp(rx, expected, sizeof expected) == 0);

    // A mouse click doesn't close it; a key press does (and isn't sent).
    input_mouse_report(0, 0, 0, 1);
    input_mouse_report(0, 0, 0, 0);
    run_card();
    CHECK(memmap_is_open());
    press(KEY_A);
    CHECK(!memmap_is_open());
    CHECK(shown_equals(before));
    CHECK(receive_events(rx, sizeof rx) == 3 && rx[0] == 0x00 && rx[1] == KEY_A);   // the release

    // Host commands wait while it is open, and run once it closes.
    press_map_key();
    receive_events(rx, sizeof rx);
    uint8_t buf[8];
    spi_send(buf, fc_clear(buf, sizeof buf, 0));
    run_card();
    CHECK(memmap_is_open());
    CHECK(fb_get_pixel(&card, 0, 0) == RED);
    press(KEY_A);
    CHECK(!memmap_is_open());
    CHECK(fb_get_pixel(&card, 0, 0) == 0);
    free(before);
}

static void test_graphics_double_buffer(void)
{
    start_card(FB_RES_640X480, true);
    // The host draws into the back buffer; the shown one stays black.
    draw_stripes();
    uint8_t *before = copy_shown();
    size_t size = (size_t)card.stride * card.height;
    uint8_t *back = malloc(size);
    memcpy(back, card.pixels, size);

    press_map_key();
    CHECK(memmap_is_open());
    CHECK(!shown_equals(before));                  // drawn on screen
    CHECK(memcmp(back, card.pixels, size) == 0);   // back buffer untouched
    press(KEY_A);
    CHECK(shown_equals(before));
    CHECK(memcmp(back, card.pixels, size) == 0);
    free(before);
    free(back);
}

static void test_graphics_small_screen(void)
{
    start_card(FB_RES_320X240, false);
    draw_stripes();
    uint8_t *before = copy_shown();
    press_map_key();
    CHECK(memmap_is_open());
    CHECK(reference_match(&card, "memmap_320x240"));
    press(KEY_A);
    CHECK(shown_equals(before));
    free(before);
}

// The saved pixels are run-length encoded: a plain screen, one with no two
// neighboring bytes alike, and runs cut by single bytes all come back exactly.
static void check_restored(void (*paint)(void))
{
    start_card(FB_RES_640X480, false);
    paint();
    uint8_t *before = copy_shown();
    press_map_key();
    CHECK(memmap_is_open());
    press(KEY_A);
    CHECK(!memmap_is_open());
    CHECK(shown_equals(before));
    free(before);
}

static void paint_plain(void)
{
    fb_clear(&card, YELLOW);
}

static void paint_noise(void)
{
    uint32_t seed = 12345;
    for (int i = 0; i < card.stride * card.height; i++) {
        seed = seed * 1103515245 + 12345;
        card.pixels[i] = (uint8_t)(seed >> 16);
    }
}

static void paint_mixed(void)
{
    // Runs of 1..200 bytes alternating with lone bytes: every run and literal length.
    int len = 1;
    for (int i = 0; i < card.stride * card.height;) {
        for (int k = 0; k < len && i < card.stride * card.height; k++)
            card.pixels[i++] = 0x11;
        if (i < card.stride * card.height)
            card.pixels[i++] = (uint8_t)len;
        len = len % 200 + 1;
    }
}

static void test_saved_pixels_rle(void)
{
    check_restored(paint_plain);
    check_restored(paint_noise);
    check_restored(paint_mixed);
}

// ---- terminal mode ------------------------------------------------------------

static void test_terminal_mode(void)
{
    start_card(FB_RES_640X480, false);
    CHECK(comm_start_terminal());
    comm_test_uart_send((const uint8_t *)"hello", 5);
    uint8_t reply[64];
    while (comm_test_uart_take(reply, sizeof reply) > 0) {
    }
    uint8_t *before = copy_shown();

    press_map_key();
    CHECK(memmap_is_open());
    // The arena is given to libvterm in terminal mode: no slots in the map.
    CHECK(slot_memory_size() == 0);
    comm_test_uart_send((const uint8_t *)"\r\nworld", 7);   // waits in the UART queue
    CHECK(shown_equals(before) == false);   // the box is up
    CHECK(comm_test_uart_take(reply, sizeof reply) == 0);   // the A below isn't typed either

    press(KEY_A);
    CHECK(!memmap_is_open());
    CHECK(comm_test_uart_take(reply, sizeof reply) == 0);   // the closing key isn't typed
    // The terminal goes on: the waiting text shows now.
    run_card();
    CHECK(!shown_equals(before));
    free(before);
}

// ---- demo ---------------------------------------------------------------------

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
    input_key(KEY_DOWN, true);   // from the last menu item round to the first: the plasma
    input_key(KEY_DOWN, false);
    run_frames(3);
    input_key(KEY_ENTER, true);
    input_key(KEY_ENTER, false);
    run_frames(5);
    CHECK(card.resolution == FB_RES_320X240 && fb_is_double(&card));

    // Opened between two frames, so the frame on screen is the one under the box.
    while (fb_swap_pending(&card))
        output_frame();
    uint8_t *before = copy_shown();
    input_key(KEY_LCTRL, true);
    input_key(KEY_LSHIFT, true);
    input_key(KEY_F12, true);
    comm_poll();
    CHECK(memmap_is_open());
    uint8_t *with_map = copy_shown();
    CHECK(!shown_equals(before));

    // The demo is paused (the plasma would move), host bytes still dropped.
    spi_send(cmd, fc_demo(cmd, sizeof cmd));
    run_frames(10);
    CHECK(memmap_is_open());
    CHECK(shown_equals(with_map));

    input_key(KEY_F12, false);
    input_key(KEY_LSHIFT, false);
    input_key(KEY_LCTRL, false);
    input_key(KEY_A, true);
    comm_poll();
    CHECK(!memmap_is_open());
    CHECK(shown_equals(before));
    run_frames(5);
    CHECK(!shown_equals(before));   // the plasma moves again
    CHECK(card.resolution == FB_RES_320X240);   // the A didn't leave the page

    free(before);
    free(with_map);
    demo_stop();
}

int main(void)
{
    test_parts_measured_heap();
    test_parts_unmeasured_heap();
    test_is_key();
    test_graphics_open_and_close();
    test_graphics_double_buffer();
    test_graphics_small_screen();
    test_saved_pixels_rle();
    test_terminal_mode();
    test_demo();
    return check_exit_code();
}
