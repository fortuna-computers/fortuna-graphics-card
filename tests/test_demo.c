// Demo (0xF0, task 11.2) on the test emulator: starting it, the host locked
// out, the menu and the API pages as reference images, and moving between
// them with the keyboard and the mouse.
#include "check.h"
#include "reference.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "demo/demo.h"
#include "fortuna_client.h"
#include "input/input.h"
#include "input/input_core.h"
#include "output/output.h"

#include <string.h>

enum {
    KEY_4 = 0x21,
    KEY_ENTER = 0x28,
    KEY_ESCAPE = 0x29,
    KEY_PAGE_DOWN = 0x4E,
    KEY_DOWN = 0x51,
    KEY_UP = 0x52,
};

static Framebuffer fb;

static void start_card(void)
{
    demo_stop();
    fb_free(&fb);
    CHECK(fb_set_mode(&fb, FB_RES_640X480, false));
    CHECK(output_start(&fb));
    CHECK(input_start(&fb));
    CHECK(comm_init(&fb));
}

// Core 0 then Core 1, n times: one demo frame and one VSync each.
static void run_frames(int n)
{
    for (int i = 0; i < n; i++) {
        comm_poll();
        output_frame();
    }
}

static void send(const uint8_t *bytes, int n, uint8_t *rx)
{
    comm_test_transfer(bytes, rx, (size_t)n);
}

static void start_demo(void)
{
    uint8_t cmd[1];
    send(cmd, fc_demo(cmd, sizeof cmd), nullptr);
    run_frames(3);
}

static void key(uint8_t hid)
{
    input_key(hid, true);
    input_key(hid, false);
    run_frames(3);
}

// The screen as shown (with double buffering, not the buffer being drawn).
static bool shown_matches(const char *name)
{
    Framebuffer view = {};
    if (!fb_init(&view, fb.width, fb.height))
        return false;
    memcpy(view.pixels, fb_shown(&fb), (size_t)fb.stride * fb.height);
    bool ok = reference_match(&view, name);
    fb_free(&view);
    return ok;
}

static bool on_menu(void)
{
    return fb.resolution == FB_RES_640X480 && fb_is_double(&fb);
}

static bool on_api_page(void)
{
    return fb.resolution == FB_RES_640X480 && !fb_is_double(&fb);
}

static void test_wire(void)
{
    uint8_t buf[2];
    CHECK(fc_demo(buf, sizeof buf) == 1 && buf[0] == 0xF0);
    CHECK(fc_demo(buf, 0) == -1);
}

// Bytes after 0xF0, in the same transfer or later ones, are never run, and
// the card sends nothing back: no info answer, no key events.
static void test_host_locked_out(void)
{
    start_card();
    CHECK(!demo_running());
    uint8_t tx[8];
    int n = fc_demo(tx, sizeof tx);
    n += fc_mode_switch(tx + n, sizeof tx - (size_t)n, FC_MODE_SINGLE, FC_RESOLUTION_320X240);
    send(tx, n, nullptr);
    CHECK(demo_running());
    run_frames(3);
    CHECK(on_menu());

    input_keyboard_connected(true);
    input_key(KEY_UP, true);
    input_key(KEY_UP, false);
    uint8_t info[1], rx[32];
    send(info, fc_info(info, sizeof info), nullptr);
    run_frames(2);
    uint8_t idle[32];
    memset(idle, 0xFF, sizeof idle);
    send(idle, sizeof idle, rx);
    bool quiet = true;
    for (size_t i = 0; i < sizeof rx; i++)
        quiet = quiet && rx[i] == 0xFF;
    CHECK(quiet);
}

static void test_menu_picture(void)
{
    start_card();
    start_demo();
    run_frames(30);
    CHECK(on_menu());
    CHECK(shown_matches("demo_menu"));
}

static void test_keyboard_navigation(void)
{
    start_card();
    start_demo();
    input_keyboard_connected(true);

    // Sections without pages can't be opened.
    key(KEY_DOWN);   // from the last item (API reference) to the first
    key(KEY_ENTER);
    CHECK(on_menu());

    key(KEY_UP);     // back to the API reference
    key(KEY_ENTER);
    CHECK(on_api_page());
    CHECK(shown_matches("demo_api_shapes"));

    key(KEY_PAGE_DOWN);   // the last page: stays
    CHECK(on_api_page());
    key(KEY_ESCAPE);
    CHECK(on_menu());

    key(KEY_4);           // number keys open a section directly
    CHECK(on_api_page());
}

static void test_mouse_navigation(void)
{
    start_card();
    start_demo();
    input_mouse_connected(true);
    // The pointer starts in the middle; the API reference item is the fourth
    // on the right.
    input_mouse_report(150, 122, 0, 0);
    input_mouse_report(0, 0, 0, 1 << INPUT_BUTTON_LEFT);
    input_mouse_report(0, 0, 0, 0);
    run_frames(3);
    CHECK(on_api_page());

    // The middle of the footer goes back to the menu.
    input_mouse_report(0, 400, 0, 0);
    input_mouse_report(0, 0, 0, 1 << INPUT_BUTTON_LEFT);
    input_mouse_report(0, 0, 0, 0);
    run_frames(3);
    CHECK(on_menu());
}

int main(void)
{
    test_wire();
    test_host_locked_out();
    test_menu_picture();
    test_keyboard_navigation();
    test_mouse_navigation();
    demo_stop();
    return check_exit_code();
}
