// Graphics mode's setup menu (Ctrl+F12, input/graphics_setup.h) on the test
// emulator: the box overlay, the keyboard layout at once, the aspect ratio
// when it closes (event 12, a 16:9 resolution falling back to its 4:3 one),
// the keys and mouse it keeps from the host, and where it doesn't open
// (terminal mode, the demo).
#include "check.h"
#include "reference.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "config/test/config_storage_test.h"
#include "demo/demo.h"
#include "fortuna_client.h"
#include "framebuffer/box_overlay.h"
#include "input/graphics_setup.h"
#include "input/input.h"
#include "input/input_core.h"
#include "memmap/memmap.h"
#include "output/output.h"

#include <stdlib.h>
#include <string.h>

enum {
    KEY_A = 0x04,
    KEY_Y = 0x1C,
    KEY_ENTER = 0x28,
    KEY_ESCAPE = 0x29,
    KEY_F12 = 0x45,
    KEY_RIGHT = 0x4F,
    KEY_LEFT = 0x50,
    KEY_DOWN = 0x51,
    KEY_LCTRL = 0xE0,
    KEY_LSHIFT = 0xE1,
    RED = 8,
    YELLOW = 14,
};

static Framebuffer card;

static void start_card(FbResolution resolution)
{
    demo_stop();
    comm_stop();
    output_stop();
    fb_free(&card);
    CHECK(fb_set_mode(&card, resolution, false));
    CHECK(output_start(&card));
    CHECK(input_start(&card));
    CHECK(comm_init(&card));
    input_keyboard_connected(true);
    input_mouse_connected(true);
    input_set_layout(layouts[0]);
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

// The events waiting, parsed; returns how many.
static int receive_events(FcEvent *out, int max)
{
    run_card();
    uint8_t idle[256], rx[256];
    memset(idle, 0xFF, sizeof idle);
    comm_test_transfer(idle, rx, sizeof idle);
    FcParser p;
    fc_parser_init(&p);
    int n = 0;
    for (size_t i = 0; i < sizeof rx && rx[i] != 0xFF; i++)
        if (fc_parser_feed(&p, rx[i], &out[n < max ? n : max - 1]) && n < max)
            n++;
    return n;
}

static void drain_events(void)
{
    FcEvent ev[32];
    receive_events(ev, 32);
}

static void press(uint8_t hid)
{
    input_key(hid, true);
    input_key(hid, false);
    run_card();
}

static void press_menu_key(void)
{
    input_key(KEY_LCTRL, true);
    input_key(KEY_F12, true);
    input_key(KEY_F12, false);
    input_key(KEY_LCTRL, false);
    run_card();
}

static void switch_mode(FcMode mode, FcResolution resolution)
{
    uint8_t buf[4];
    spi_send(buf, fc_mode_switch(buf, sizeof buf, mode, resolution));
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

static void draw_stripes(void)
{
    for (int16_t x = 0; x < card.width; x += 8)
        fb_fill_rect(&card, x, 0, 4, (uint16_t)card.height, x % 16 == 0 ? RED : YELLOW);
}

// ---- tests --------------------------------------------------------------------

static void test_opens_as_overlay(void)
{
    start_card(FB_RES_640X480);
    run_card();   // Core 0 publishes: graphics mode allows the menu
    draw_stripes();
    size_t size = (size_t)card.stride * card.height;
    uint8_t *before = malloc(size);
    memcpy(before, fb_shown(&card), size);

    press_menu_key();
    CHECK(graphics_setup_is_open());
    CHECK(reference_match(capture(), "graphics_setup_640x480"));
    CHECK(memcmp(fb_shown(&card), before, size) == 0);   // the pixels are untouched

    // The host got Ctrl, pressed and released, never F12.
    FcEvent ev[8];
    int n = receive_events(ev, 8);
    CHECK(n == 2);
    for (int i = 0; i < n; i++)
        CHECK(ev[i].type == FC_EV_KEYBOARD && ev[i].key.hid != KEY_F12);

    // Keys pressed while open are the menu's, modifiers too, releases
    // included; the RAM map's Ctrl+Shift+F12 just closes the menu (F12).
    press(KEY_A);
    CHECK(graphics_setup_is_open());
    input_key(KEY_LCTRL, true);
    input_key(KEY_LSHIFT, true);
    press(KEY_F12);
    CHECK(!graphics_setup_is_open() && !memmap_is_open() && !fb_box_shown(&card));
    input_key(KEY_LSHIFT, false);
    input_key(KEY_LCTRL, false);
    n = receive_events(ev, 8);
    CHECK(n == 0);   // nothing changed: no aspect event either
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);
    free(before);
}

static void test_keyboard_layout(void)
{
    start_card(FB_RES_640X480);
    run_card();
    int writes = config_storage_test_writes();
    press_menu_key();
    drain_events();
    press(KEY_DOWN);                   // Keyboard
    for (int i = 0; i < 4; i++)        // US, US Intl, ABNT2, UK, German
        press(KEY_RIGHT);
    CHECK(reference_match(capture(), "graphics_setup_keyboard"));
    press(KEY_ENTER);
    CHECK(!graphics_setup_is_open());
    run_card();
    CHECK(config_storage_test_writes() > writes);   // saved

    press(KEY_Y);   // German: the Y key gives z
    FcEvent ev[4];
    int n = receive_events(ev, 4);
    CHECK(n == 2 && ev[0].type == FC_EV_KEYBOARD && ev[0].key.ch == 'z');

    // Back to US for the other tests (and the saved settings).
    press_menu_key();
    press(KEY_DOWN);
    for (int i = 0; i < 4; i++)
        press(KEY_LEFT);
    press(KEY_ENTER);
    run_card();
    drain_events();
    press(KEY_Y);
    n = receive_events(ev, 4);
    CHECK(n == 2 && ev[0].key.ch == 'y');
}

// Steps the aspect ratio item to `aspect` (4:3 or 16:9) and closes the menu.
static void choose_aspect(OutputAspect aspect)
{
    press_menu_key();
    for (int i = 0; i < 3 && output_aspect() != aspect; i++) {
        press(KEY_RIGHT);
        press(KEY_ENTER);
        run_card();
        if (output_aspect() == aspect)
            return;
        press_menu_key();
    }
    press(KEY_ESCAPE);
    run_card();
}

static bool aspect_event(OutputAspect aspect)
{
    FcEvent ev[16];
    int n = receive_events(ev, 16);
    int found = 0;
    for (int i = 0; i < n; i++)
        if (ev[i].type == FC_EV_ASPECT_CHANGED)
            found += (int)ev[i].aspect == (int)aspect ? 1 : 100;
    return found == 1;
}

static void test_aspect_wider(void)
{
    start_card(FB_RES_640X480);
    run_card();
    draw_stripes();
    drain_events();
    choose_aspect(OUTPUT_ASPECT_16_9);
    CHECK(output_aspect() == OUTPUT_ASPECT_16_9);
    CHECK(aspect_event(OUTPUT_ASPECT_16_9));
    // Pillarboxed: the framebuffer and its pixels stay.
    CHECK(card.resolution == FB_RES_640X480 && fb_get_pixel(&card, 0, 0) == RED);
}

static void test_aspect_back_to_4_3(FcMode mode, FcResolution wide, FbResolution narrow)
{
    start_card(FB_RES_640X480);
    uint8_t buf[4];
    spi_send(buf, fc_aspect_ratio(buf, sizeof buf, FC_ASPECT_16_9));
    switch_mode(mode, wide);
    CHECK(output_aspect() == OUTPUT_ASPECT_16_9 && card.width >= 424 && card.width % 424 == 0);
    drain_events();
    choose_aspect(OUTPUT_ASPECT_4_3);
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);
    CHECK(card.resolution == narrow);
    CHECK(aspect_event(OUTPUT_ASPECT_4_3));
    // Same mode, the 4:3 resolution: the info query says so.
    spi_send(buf, fc_info(buf, sizeof buf));
    FcEvent ev[4];
    CHECK(receive_events(ev, 4) == 1 && ev[0].type == FC_EV_INFO);
    CHECK(ev[0].info.mode == mode && ev[0].info.resolution == (uint8_t)narrow);
}

static void test_mouse_kept(void)
{
    start_card(FB_RES_640X480);
    uint8_t buf[8];
    spi_send(buf, fc_motion_events(buf, sizeof buf, 0, true));
    run_card();
    input_mouse_report(0, 0, 0, 1);   // left held before the menu opens
    drain_events();
    press_menu_key();
    drain_events();
    input_mouse_report(5, 5, 1, 1 | 2);   // motion, wheel and right: the menu's
    input_mouse_report(0, 0, 0, 2);       // left let go: its release goes through
    input_mouse_report(0, 0, 0, 0);       // right's release: its press wasn't sent
    FcEvent ev[8];
    int n = receive_events(ev, 8);
    CHECK(n == 1 && ev[0].type == FC_EV_MOUSE_BUTTON && !ev[0].pressed
          && ev[0].mouse_button.button == 0);
    press(KEY_ESCAPE);
    input_mouse_report(1, 0, 0, 0);
    n = receive_events(ev, 8);
    CHECK(n == 1 && ev[0].type == FC_EV_MOUSE_MOTION);
}

static void test_not_in_terminal_or_demo(void)
{
    start_card(FB_RES_640X480);
    CHECK(comm_start_terminal());
    run_card();
    press_menu_key();
    CHECK(!graphics_setup_is_open());   // the terminal's own menu takes it
    press(KEY_ESCAPE);

    start_card(FB_RES_640X480);
    uint8_t cmd[1];
    spi_send(cmd, fc_demo(cmd, sizeof cmd));
    run_card();
    press_menu_key();
    CHECK(!graphics_setup_is_open());
    demo_stop();
}

int main(void)
{
    test_opens_as_overlay();
    test_keyboard_layout();
    test_aspect_wider();
    test_aspect_back_to_4_3(FC_MODE_SINGLE, FC_RESOLUTION_848X480, FB_RES_640X480);
    test_aspect_back_to_4_3(FC_MODE_SINGLE, FC_RESOLUTION_848X240, FB_RES_640X240);
    test_aspect_back_to_4_3(FC_MODE_GUI, FC_RESOLUTION_424X240, FB_RES_320X240);
    test_mouse_kept();
    test_not_in_terminal_or_demo();
    return check_exit_code();
}
