// Mouse round (tasks 2.1, 2.3, 2.6, 3.3) on the test emulator: the pointer
// state and its drawing (framebuffer pointer.h), the input core (movement
// kept on screen, button and wheel events, hot-plug, queue overflow) and
// the protocol side (0x96, 0xF2, mouse events, the info query's mouse bit).
#include "check.h"
#include "reference.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/pointer.h"
#include "input/input.h"
#include "input/input_core.h"
#include "output/output.h"
#include "output_test.h"

#include <string.h>

// ---- Pointer state ---------------------------------------------------------

static void test_pointer_centred_and_kept_visible(void)
{
    Framebuffer fb = {};
    CHECK(fb_set_mode(&fb, FB_RES_640X480, false));
    CHECK(fb.pointer.x == 320 && fb.pointer.y == 240);
    CHECK(!fb_pointer_frame(&fb).visible);   // no mouse yet
    fb_pointer_set_mouse(&fb, true);
    CHECK(fb_pointer_frame(&fb).visible);    // shown by default with a mouse

    fb_pointer_move(&fb, 100, 100);
    CHECK(fb_set_mode(&fb, FB_RES_320X240, true));
    CHECK(fb.pointer.x == 160 && fb.pointer.y == 120);   // centred again
    CHECK(fb_pointer_frame(&fb).visible);                 // still shown
    fb_pointer_show(&fb, false);
    CHECK(fb_set_mode(&fb, FB_RES_640X240, false));
    CHECK(fb.pointer.x == 320 && fb.pointer.y == 120);
    CHECK(!fb_pointer_frame(&fb).visible);                // still hidden by the host
    fb_free(&fb);

    CHECK(fb_init(&fb, 7, 5));
    CHECK(fb.pointer.x == 3 && fb.pointer.y == 2);
    fb_free(&fb);
}

static void test_pointer_kept_on_screen(void)
{
    Framebuffer fb = {};
    CHECK(fb_set_mode(&fb, FB_RES_320X240, false));
    fb_pointer_move(&fb, -1000, -1000);
    CHECK(fb.pointer.x == 0 && fb.pointer.y == 0);
    fb_pointer_move(&fb, 1, 0);
    CHECK(fb.pointer.x == 1 && fb.pointer.y == 0);
    fb_pointer_move(&fb, 30000, 30000);
    CHECK(fb.pointer.x == 319 && fb.pointer.y == 239);   // the tip reaches the last pixel
    fb_pointer_move(&fb, INT16_MIN, INT16_MAX);
    CHECK(fb.pointer.x == 0 && fb.pointer.y == 239);
    fb_free(&fb);
}

// ---- Pointer drawing -------------------------------------------------------

// What the screen shows, as a framebuffer: rows with the pointer overlaid.
static void screen_of(const Framebuffer *fb, Framebuffer *screen)
{
    CHECK(fb_init(screen, fb->width, fb->height));
    FbPointerFrame p = fb_pointer_frame(fb);
    for (int y = 0; y < fb->height; y++) {
        uint8_t *row = &screen->pixels[y * screen->stride];
        memcpy(row, &fb_shown(fb)[y * fb->stride], (size_t)fb->stride);
        fb_pointer_overlay_row(fb, p, y, row);
    }
}

static void test_pointer_drawing(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 40, 24));
    fb_fill_rect(&fb, 0, 0, 20, 24, 4);   // two backgrounds, so both colors of the arrow show
    fb_fill_rect(&fb, 20, 0, 20, 24, 9);
    uint8_t before[20 * 24];
    memcpy(before, fb.pixels, sizeof before);

    // Hidden: the screen is the framebuffer.
    Framebuffer screen = {};
    screen_of(&fb, &screen);
    CHECK(memcmp(screen.pixels, fb.pixels, sizeof before) == 0);
    fb_free(&screen);

    // Odd x (the arrow starts in a low nibble), crossing both backgrounds.
    fb_pointer_set_mouse(&fb, true);
    fb_pointer_move(&fb, 15 - fb.pointer.x, 2 - fb.pointer.y);
    screen_of(&fb, &screen);
    CHECK(reference_match(&screen, "pointer"));
    // Tip: black; the pixel right of the tip on the second row: white.
    CHECK(fb_get_pixel(&screen, 15, 2) == 0x0);
    CHECK(fb_get_pixel(&screen, 16, 3) == 0xF);
    CHECK(fb_get_pixel(&screen, 17, 2) == 4);   // transparent
    fb_free(&screen);

    // At the bottom-right corner the arrow hangs off both edges.
    fb_pointer_move(&fb, 100, 100);
    screen_of(&fb, &screen);
    CHECK(reference_match(&screen, "pointer_corner"));
    fb_free(&screen);

    // The framebuffer itself is never touched.
    CHECK(memcmp(fb.pixels, before, sizeof before) == 0);
    fb_free(&fb);
}

static void test_pointer_in_capture(void)
{
    // The test output captures what the screen shows, pointer included.
    Framebuffer fb = {};
    CHECK(fb_set_mode(&fb, FB_RES_320X240, false));
    CHECK(output_start(&fb));
    fb_clear(&fb, 1);
    fb_pointer_set_mouse(&fb, true);
    CHECK(output_test_save_hex("mouse_capture.txt"));
    FILE *file = fopen("mouse_capture.txt", "r");
    CHECK(file != nullptr);
    char line[400];
    for (int y = 0; file != nullptr && y <= 121; y++)
        CHECK(fgets(line, sizeof line, file) != nullptr);
    if (file != nullptr)
        fclose(file);
    // Row 121, from x = 159: background, then the arrow's black, white, black, then background.
    CHECK(strncmp(&line[159], "10f01", 5) == 0);
    output_stop();
    fb_free(&fb);
}

// ---- Input core ------------------------------------------------------------

static Framebuffer input_fb;

static void start_input(FbResolution resolution)
{
    fb_free(&input_fb);
    CHECK(fb_set_mode(&input_fb, resolution, false));
    CHECK(input_start(&input_fb));
}

static int drain(InputEvent *events, int max)
{
    int n = 0;
    InputEvent ev;
    while (input_next_event(&ev))
        if (n < max)
            events[n++] = ev;
    return n;
}

static void test_motion(void)
{
    start_input(FB_RES_640X480);
    InputEvent ev[8];
    input_mouse_report(10, -5, 0, 0);
    CHECK(drain(ev, 8) == 1);
    CHECK(ev[0].type == INPUT_MOUSE_MOTION);
    CHECK(ev[0].x == 330 && ev[0].y == 235 && ev[0].dx == 10 && ev[0].dy == -5);
    CHECK(input_fb.pointer.x == 330 && input_fb.pointer.y == 235);

    // At the edge the pointer stops, but the movement still reaches the host.
    input_mouse_report(-1000, 0, 0, 0);
    CHECK(drain(ev, 8) == 1);
    CHECK(ev[0].x == 0 && ev[0].dx == -1000);

    // No movement, no change: nothing.
    input_mouse_report(0, 0, 0, 0);
    CHECK(drain(ev, 8) == 0);
}

static void test_buttons_and_wheel(void)
{
    start_input(FB_RES_320X240);
    InputEvent ev[16];

    // Move and press in one report: the motion first, then the press where the pointer now is.
    input_mouse_report(5, 5, 0, 1 << INPUT_BUTTON_LEFT);
    CHECK(drain(ev, 16) == 2);
    CHECK(ev[0].type == INPUT_MOUSE_MOTION && ev[0].buttons == 1);
    CHECK(ev[1].type == INPUT_MOUSE_BUTTON && ev[1].button == INPUT_BUTTON_LEFT && ev[1].pressed);
    CHECK(ev[1].x == 165 && ev[1].y == 125 && ev[1].buttons == 1);

    // Held: no new event. Then right down and left up in the same report.
    input_mouse_report(0, 0, 0, 1);
    CHECK(drain(ev, 16) == 0);
    input_mouse_report(0, 0, 0, 1 << INPUT_BUTTON_RIGHT);
    CHECK(drain(ev, 16) == 2);
    CHECK(ev[0].button == INPUT_BUTTON_LEFT && !ev[0].pressed);
    CHECK(ev[1].button == INPUT_BUTTON_RIGHT && ev[1].pressed && ev[1].buttons == 2);

    // Buttons beyond middle (back, forward) are ignored.
    input_mouse_report(0, 0, 0, 2 | 0x18);
    CHECK(drain(ev, 16) == 0);
    input_mouse_report(0, 0, 0, 0);
    CHECK(drain(ev, 16) == 1 && !ev[0].pressed);

    // Wheel: one press per notch, never released; at most 8 per report.
    input_mouse_report(0, 0, 2, 0);
    CHECK(drain(ev, 16) == 2);
    CHECK(ev[0].button == INPUT_BUTTON_WHEEL_UP && ev[0].pressed);
    CHECK(ev[1].button == INPUT_BUTTON_WHEEL_UP);
    input_mouse_report(0, 0, -100, 0);
    CHECK(drain(ev, 16) == 8);
    CHECK(ev[7].button == INPUT_BUTTON_WHEEL_DOWN && ev[7].pressed);
}

static void test_hot_plug(void)
{
    start_input(FB_RES_640X480);
    InputEvent ev[8];
    CHECK(!input_mouse_is_connected());
    input_mouse_connected(true);
    CHECK(input_mouse_is_connected());

    input_mouse_report(0, 0, 0, 1 << INPUT_BUTTON_LEFT | 1 << INPUT_BUTTON_MIDDLE);
    CHECK(drain(ev, 8) == 2);
    // Unplugged with buttons held: they are released, so none stays stuck.
    input_mouse_connected(false);
    CHECK(!input_mouse_is_connected());
    CHECK(drain(ev, 8) == 2);
    CHECK(ev[0].button == INPUT_BUTTON_LEFT && !ev[0].pressed);
    CHECK(ev[1].button == INPUT_BUTTON_MIDDLE && !ev[1].pressed && ev[1].buttons == 0);

    // Plugged in again: starts with nothing held.
    input_mouse_connected(true);
    input_mouse_report(0, 0, 0, 0);
    CHECK(drain(ev, 8) == 0);
}

static void test_queue_overflow(void)
{
    start_input(FB_RES_640X480);
    for (int i = 0; i < 70; i++)
        input_mouse_report(1, 0, 0, 0);
    InputEvent ev[80];
    CHECK(drain(ev, 80) == 64);
    CHECK(ev[63].x == 320 + 64);   // the newest ones were dropped
    CHECK(input_take_dropped() == 6);
    CHECK(input_take_dropped() == 0);
    CHECK(input_fb.pointer.x == 390);   // the pointer still moved
}

// ---- Protocol ----------------------------------------------------------------

static Framebuffer card_fb;

static void start_card(void)
{
    fb_free(&card_fb);
    CHECK(fb_set_mode(&card_fb, FB_RES_640X480, false));
    CHECK(output_start(&card_fb));
    CHECK(input_start(&card_fb));
    CHECK(comm_init(&card_fb));
}

static void send(const uint8_t *cmd, int len)
{
    CHECK(len > 0);
    comm_test_transfer(cmd, nullptr, (size_t)len);
}

// Clocks idle bytes and parses what comes back, up to max events.
static int receive(FcEvent *events, int max)
{
    uint8_t idle[256];
    uint8_t rx[sizeof idle];
    memset(idle, 0xFF, sizeof idle);
    comm_test_transfer(idle, nullptr, 0);   // runs the card: forwards input events
    comm_test_transfer(idle, rx, sizeof idle);
    FcParser parser;
    fc_parser_init(&parser);
    int n = 0;
    FcEvent ev;
    for (size_t i = 0; i < sizeof rx; i++)
        if (fc_parser_feed(&parser, rx[i], &ev) && n < max)
            events[n++] = ev;
    CHECK(parser.len == 0);   // no event cut off
    return n;
}

static void test_pointer_command(void)
{
    start_card();
    // Shown by default, but only while a mouse is connected (hot-plug).
    CHECK(!fb_pointer_frame(&card_fb).visible);
    input_mouse_connected(true);
    CHECK(fb_pointer_frame(&card_fb).visible);
    input_mouse_connected(false);
    CHECK(!fb_pointer_frame(&card_fb).visible);

    // Hidden by the host: stays hidden when a mouse comes back.
    uint8_t cmd[4];
    send(cmd, fc_pointer(cmd, sizeof cmd, false));
    CHECK(cmd[0] == 0xF2 && cmd[1] == 0);
    input_mouse_connected(true);
    CHECK(!fb_pointer_frame(&card_fb).visible);
    send(cmd, fc_pointer(cmd, sizeof cmd, true));
    CHECK(cmd[1] == 1);
    CHECK(fb_pointer_frame(&card_fb).visible);
    send(cmd, fc_pointer(cmd, sizeof cmd, false));
    const uint8_t any_nonzero[] = { 0xF2, 0x80 };
    send(any_nonzero, 2);
    CHECK(fb_pointer_frame(&card_fb).visible);
    // Shown again with no mouse: still nothing to draw.
    input_mouse_connected(false);
    CHECK(!fb_pointer_frame(&card_fb).visible);
    CHECK(fc_pointer(cmd, 1, true) == -1);
}

static void test_mouse_events(void)
{
    start_card();
    FcEvent ev[8];

    // Motion is off by default: only the click comes through.
    input_mouse_report(3, 4, 0, 1 << INPUT_BUTTON_RIGHT);
    CHECK(receive(ev, 8) == 1);
    CHECK(ev[0].type == FC_EV_MOUSE_BUTTON && ev[0].pressed && ev[0].modifiers == 0);
    CHECK(ev[0].mouse_button.button == FC_BUTTON_RIGHT);
    CHECK(ev[0].mouse_button.x == 323 && ev[0].mouse_button.y == 244);
    CHECK(ev[0].window == 0 && ev[0].part == FC_PART_CLIENT);

    uint8_t cmd[8];
    CHECK(fc_motion_events(cmd, sizeof cmd, 0, true) == 4 && cmd[0] == 0x96 && cmd[1] == 0
          && cmd[2] == 0 && cmd[3] == 1);
    send(cmd, 4);
    // Outside GUI mode only window 0 exists: another window is dropped.
    send(cmd, fc_motion_events(cmd, sizeof cmd, 1, false));
    input_mouse_report(-2, 1, 0, 1 << INPUT_BUTTON_RIGHT);
    CHECK(receive(ev, 8) == 1);
    CHECK(ev[0].type == FC_EV_MOUSE_MOTION && !ev[0].pressed);
    CHECK(ev[0].mouse_motion.x == 321 && ev[0].mouse_motion.y == 245);
    CHECK(ev[0].mouse_motion.dx == -2 && ev[0].mouse_motion.dy == 1);
    CHECK(ev[0].mouse_motion.buttons == 1 << FC_BUTTON_RIGHT);
    CHECK(ev[0].window == 0 && ev[0].part == FC_PART_CLIENT);

    // Motions waiting together are merged; a click in between keeps them apart.
    input_mouse_report(1, 0, 0, 2);
    input_mouse_report(1, 0, 0, 2);
    input_mouse_report(0, 0, 0, 0);
    input_mouse_report(0, 3, 0, 0);
    input_mouse_report(0, 3, 1, 0);
    CHECK(receive(ev, 8) == 4);
    CHECK(ev[0].type == FC_EV_MOUSE_MOTION && ev[0].mouse_motion.dx == 2 && ev[0].mouse_motion.x == 323);
    CHECK(ev[1].type == FC_EV_MOUSE_BUTTON && !ev[1].pressed);
    CHECK(ev[2].type == FC_EV_MOUSE_MOTION && ev[2].mouse_motion.dy == 6 && ev[2].mouse_motion.y == 251);
    CHECK(ev[3].type == FC_EV_MOUSE_BUTTON && ev[3].mouse_button.button == FC_BUTTON_WHEEL_UP);

    // Off again; a new comm_init also starts with it off.
    send(cmd, fc_motion_events(cmd, sizeof cmd, 0, false));
    input_mouse_report(1, 1, 0, 0);
    CHECK(receive(ev, 8) == 0);
    send(cmd, fc_motion_events(cmd, sizeof cmd, 0, true));
    CHECK(comm_init(&card_fb));
    input_mouse_report(1, 1, 0, 0);
    CHECK(receive(ev, 8) == 0);
}

static void test_info_mouse_bit(void)
{
    start_card();
    uint8_t cmd[4];
    FcEvent ev[2];
    send(cmd, fc_info(cmd, sizeof cmd));
    CHECK(receive(ev, 2) == 1 && ev[0].type == FC_EV_INFO && !ev[0].info.mouse_connected);
    input_mouse_connected(true);
    send(cmd, fc_info(cmd, sizeof cmd));
    CHECK(receive(ev, 2) == 1 && ev[0].info.mouse_connected);
    CHECK(!ev[0].info.keyboard_connected);
}

int main(void)
{
    test_pointer_centred_and_kept_visible();
    test_pointer_kept_on_screen();
    test_pointer_drawing();
    test_pointer_in_capture();
    test_motion();
    test_buttons_and_wheel();
    test_hot_plug();
    test_queue_overflow();
    test_pointer_command();
    test_mouse_events();
    test_info_mouse_bit();
    fb_free(&input_fb);
    fb_free(&card_fb);
    return check_exit_code();
}
