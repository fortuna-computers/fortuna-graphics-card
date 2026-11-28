// Framebuffer tasks 6.4 (resolutions, allocation on mode switch) and 6.5
// (double buffering with swap at VSync), plus their commands: mode switch
// (0x01) and swap buffers (0x2C) through the test emulator, where each
// output_frame call is one VSync.
#include "check.h"

#include "comm/comm.h"
#include "comm/rx_queue.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"
#include "framebuffer/palette.h"
#include "output/output.h"

#include <string.h>

static size_t buffer_size(const Framebuffer *fb)
{
    return (size_t)fb->stride * (size_t)fb->height;
}

// Whether every byte of a buffer of fb's size is the given value.
static bool all(const Framebuffer *fb, const uint8_t *pixels, uint8_t byte)
{
    for (size_t i = 0; i < buffer_size(fb); i++)
        if (pixels[i] != byte)
            return false;
    return true;
}

static uint8_t shown_pixel(const Framebuffer *fb, int x, int y)
{
    uint8_t byte = fb_shown(fb)[y * fb->stride + x / 2];
    return x % 2 == 0 ? byte >> 4 : byte & 0x0F;
}

// ---- Framebuffer ----------------------------------------------------------

static void test_resolutions(void)
{
    static const struct {
        FbResolution res;
        int w, h;
    } cases[] = {
        { FB_RES_640X480, 640, 480 },
        { FB_RES_640X240, 640, 240 },
        { FB_RES_320X240, 320, 240 },
    };
    Framebuffer fb = {};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        CHECK(fb_set_mode(&fb, cases[i].res, false));
        CHECK(fb.width == cases[i].w && fb.height == cases[i].h);
        CHECK(fb.stride == cases[i].w / 2);
        CHECK(fb.resolution == cases[i].res);
        CHECK(!fb_is_double(&fb));
        CHECK(fb_shown(&fb) == fb.pixels);
        CHECK(all(&fb, fb.pixels, 0));
        fb_set_pixel(&fb, (int16_t)(cases[i].w - 1), (int16_t)(cases[i].h - 1), 7);   // in bounds
        CHECK(fb_get_pixel(&fb, (int16_t)(cases[i].w - 1), (int16_t)(cases[i].h - 1)) == 7);
    }
    fb_free(&fb);
    CHECK(fb.pixels == nullptr && fb.buffers[0] == nullptr && fb.buffers[1] == nullptr);
}

static void test_mode_switch_clears_and_reallocates(void)
{
    Framebuffer fb = {};
    CHECK(fb_set_mode(&fb, FB_RES_320X240, true));
    fb_clear(&fb, 5);
    fb_request_swap(&fb);
    CHECK(fb_set_mode(&fb, FB_RES_640X480, false));   // double -> single, bigger
    CHECK(fb.width == 640 && !fb_is_double(&fb));
    CHECK(all(&fb, fb.pixels, 0));
    CHECK(!fb_swap_pending(&fb));                      // a pending swap is dropped
    CHECK(fb_set_mode(&fb, FB_RES_640X480, true));    // same size, now double
    CHECK(fb_is_double(&fb));
    CHECK(all(&fb, fb.buffers[0], 0) && all(&fb, fb.buffers[1], 0));
    fb_free(&fb);
}

static void test_bad_resolution_keeps_mode(void)
{
    Framebuffer fb = {};
    CHECK(fb_set_mode(&fb, FB_RES_320X240, true));
    fb_clear(&fb, 3);
    uint8_t *pixels = fb.pixels;
    CHECK(!fb_set_mode(&fb, FB_RES_COUNT, false));
    CHECK(!fb_set_mode(&fb, (FbResolution)-1, false));
    CHECK(fb.pixels == pixels);   // nothing freed: rejected before touching memory
    CHECK(fb.width == 320 && fb_is_double(&fb) && fb.resolution == FB_RES_320X240);
    CHECK(fb_get_pixel(&fb, 0, 0) == 3);
    fb_free(&fb);

    Framebuffer empty = {};
    CHECK(!fb_set_mode(&empty, FB_RES_COUNT, true));
    CHECK(empty.pixels == nullptr);
}

static void test_init_recognizes_resolutions(void)
{
    Framebuffer fb;
    CHECK(fb_init(&fb, 640, 240));
    CHECK(fb.resolution == FB_RES_640X240);
    fb_free(&fb);
    CHECK(fb_init(&fb, 100, 50));
    CHECK(fb.resolution == FB_RES_CUSTOM);
    CHECK(fb_set_mode(&fb, FB_RES_320X240, false));   // from an fb_init framebuffer
    CHECK(fb.width == 320 && fb.resolution == FB_RES_320X240);
    fb_free(&fb);
}

static void test_double_buffer_swap(void)
{
    Framebuffer fb = {};
    CHECK(fb_set_mode(&fb, FB_RES_320X240, true));
    CHECK(fb_shown(&fb) != fb.pixels);

    fb_clear(&fb, 1);                       // frame 1, drawn off screen
    CHECK(all(&fb, fb_shown(&fb), 0x00));
    fb_vsync(&fb);                          // no request: nothing flips
    CHECK(all(&fb, fb_shown(&fb), 0x00));

    fb_request_swap(&fb);
    CHECK(fb_swap_pending(&fb));
    CHECK(all(&fb, fb_shown(&fb), 0x00));   // not before the VSync
    fb_vsync(&fb);
    CHECK(!fb_swap_pending(&fb));
    CHECK(all(&fb, fb_shown(&fb), 0x11));   // frame 1 on screen
    CHECK(all(&fb, fb.pixels, 0x00));       // drawing goes to the old front buffer

    fb_clear(&fb, 2);
    CHECK(all(&fb, fb_shown(&fb), 0x11));
    fb_request_swap(&fb);
    fb_vsync(&fb);
    CHECK(all(&fb, fb_shown(&fb), 0x22));
    CHECK(all(&fb, fb.pixels, 0x11));       // the old frame, not cleared

    // fb_to_rgb converts the drawn buffer, fb_shown_to_rgb the shown one.
    uint8_t drawn[320 * 240 * 3], shown[320 * 240 * 3];
    fb_to_rgb(&fb, drawn, 3);
    fb_shown_to_rgb(&fb, shown, 3);
    uint32_t c1 = fb_palette[1], c2 = fb_palette[2];
    CHECK(drawn[0] == (uint8_t)(c1 >> 16) && drawn[2] == (uint8_t)c1);
    CHECK(shown[0] == (uint8_t)(c2 >> 16) && shown[2] == (uint8_t)c2);
    fb_free(&fb);
}

static void test_single_buffer_swap_waits_for_vsync(void)
{
    Framebuffer fb = {};
    CHECK(fb_set_mode(&fb, FB_RES_640X240, false));
    fb_clear(&fb, 4);
    uint8_t *pixels = fb.pixels;
    fb_request_swap(&fb);
    CHECK(fb_swap_pending(&fb));
    fb_vsync(&fb);
    CHECK(!fb_swap_pending(&fb));
    CHECK(fb.pixels == pixels && fb_shown(&fb) == pixels);
    CHECK(all(&fb, pixels, 0x44));
    fb_free(&fb);
}

// ---- Commands through the test emulator -----------------------------------

static Framebuffer card;

static void start_card(void)
{
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(comm_init(&card));
}

static void stop_card(void)
{
    comm_stop();
    output_stop();
    fb_free(&card);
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

// The mode byte of an info response.
static uint8_t info_mode(void)
{
    uint8_t b[1];
    send(b, fc_info(b, sizeof b));
    uint8_t tx[FC_EVENT_MAX_SIZE], rx[FC_EVENT_MAX_SIZE];
    memset(tx, 0xFF, sizeof tx);
    comm_test_transfer(tx, rx, sizeof tx);
    CHECK(rx[0] == 0x60);
    return rx[2];
}

static void test_builders(void)
{
    uint8_t b[4];
    CHECK(fc_mode_switch(b, sizeof b, FC_MODE_DOUBLE, FC_RESOLUTION_320X240) == 2);
    CHECK(b[0] == 0x01 && b[1] == 0x22);
    CHECK(fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X240) == 2);
    CHECK(b[1] == 0x11);
    CHECK(fc_mode_switch(b, 1, FC_MODE_SINGLE, FC_RESOLUTION_640X480) == -1);
    CHECK(fc_swap(b, sizeof b) == 1);
    CHECK(b[0] == 0x2C);
    CHECK(fc_swap(b, 0) == -1);
}

static void test_mode_switch_command(void)
{
    start_card();
    CHECK(info_mode() == 0x10);

    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 9));
    switch_mode(FC_MODE_DOUBLE, FC_RESOLUTION_320X240);
    CHECK(card.width == 320 && card.height == 240 && fb_is_double(&card));
    CHECK(all(&card, card.buffers[0], 0) && all(&card, card.buffers[1], 0));
    CHECK(info_mode() == 0x22);

    switch_mode(FC_MODE_SINGLE, FC_RESOLUTION_640X240);
    CHECK(card.width == 640 && card.height == 240 && !fb_is_double(&card));
    CHECK(info_mode() == 0x11);

    // Rejected: terminal (no terminal yet), reserved mode, reserved
    // resolution. The mode and the picture stay.
    send(b, fc_clear(b, sizeof b, 6));
    uint8_t *pixels = card.pixels;
    switch_mode(FC_MODE_TERMINAL, FC_RESOLUTION_640X480);
    send((const uint8_t[]){ 0x01, 0x30 }, 2);
    send((const uint8_t[]){ 0x01, 0x13 }, 2);
    send((const uint8_t[]){ 0x01, 0x2F }, 2);
    CHECK(card.pixels == pixels && card.width == 640 && card.height == 240);
    CHECK(all(&card, card.pixels, 0x66));
    CHECK(info_mode() == 0x11);
    stop_card();
}

// Commands after a swap wait for the VSync, so nothing draws into the buffer
// about to be shown.
static void test_swap_command_holds_commands(void)
{
    start_card();
    switch_mode(FC_MODE_DOUBLE, FC_RESOLUTION_640X480);

    uint8_t b[64];
    int n = fc_rect(b, sizeof b, 0, 0, 10, 10, 3, true);    // frame 1
    n += fc_swap(b + n, sizeof b - (size_t)n);
    n += fc_rect(b + n, sizeof b - (size_t)n, 0, 0, 10, 10, 12, true);   // frame 2
    send(b, n);
    CHECK(fb_swap_pending(&card));
    CHECK(rxq_count() == 11);                 // frame 2's rect waits in the queue
    CHECK(shown_pixel(&card, 5, 5) == 0);     // frame 1 not on screen yet
    CHECK(fb_get_pixel(&card, 5, 5) == 3);    // ... and not overdrawn

    comm_poll();                              // no VSync yet: still held
    CHECK(rxq_count() == 11);

    CHECK(output_frame());                    // VSync
    CHECK(output_vsync_count() == 1);
    CHECK(shown_pixel(&card, 5, 5) == 3);     // frame 1 shown
    comm_poll();                              // held commands run now
    CHECK(rxq_count() == 0);
    CHECK(fb_get_pixel(&card, 5, 5) == 12);   // frame 2 drawn off screen
    CHECK(shown_pixel(&card, 5, 5) == 3);

    send(b, fc_swap(b, sizeof b));
    CHECK(output_frame());
    CHECK(shown_pixel(&card, 5, 5) == 12);
    CHECK(!fb_swap_pending(&card));
    stop_card();
}

static void test_swap_in_single_buffer_waits_for_vsync(void)
{
    start_card();
    uint8_t b[16];
    int n = fc_swap(b, sizeof b);
    n += fc_pixel(b + n, sizeof b - (size_t)n, 1, 1, 7);
    send(b, n);
    CHECK(fb_get_pixel(&card, 1, 1) == 0);    // held until the VSync
    CHECK(output_frame());
    comm_poll();
    CHECK(fb_get_pixel(&card, 1, 1) == 7);
    stop_card();
}

static void test_mode_switch_waits_behind_swap(void)
{
    start_card();
    switch_mode(FC_MODE_DOUBLE, FC_RESOLUTION_320X240);
    uint8_t b[2];
    send(b, fc_swap(b, sizeof b));
    CHECK(fb_swap_pending(&card));
    // The switch itself is held behind the swap like any command...
    switch_mode(FC_MODE_SINGLE, FC_RESOLUTION_320X240);
    CHECK(fb_is_double(&card));
    CHECK(output_frame());
    comm_poll();
    // ... and runs after the VSync.
    CHECK(!fb_is_double(&card) && !fb_swap_pending(&card));
    stop_card();
}

int main(void)
{
    test_resolutions();
    test_mode_switch_clears_and_reallocates();
    test_bad_resolution_keeps_mode();
    test_init_recognizes_resolutions();
    test_double_buffer_swap();
    test_single_buffer_swap_waits_for_vsync();
    test_builders();
    test_mode_switch_command();
    test_swap_command_holds_commands();
    test_swap_in_single_buffer_waits_for_vsync();
    test_mode_switch_waits_behind_swap();
    return check_exit_code();
}
