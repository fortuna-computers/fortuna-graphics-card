// 16:9 monitors (tasks 14.3, 14.4): the aspect ratio command (0x02), the
// 16:9 resolutions (3-5) and pillar mode, through the test emulator. The
// setup menu's "Aspect ratio" item is in test_terminal.c.
#include "check.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"
#include "output/aspect.h"
#include "output/output.h"
#include "sysinfo/sysinfo.h"

#include <string.h>

enum { NARROW = FC_RES_640X480 | FC_RES_640X240 | FC_RES_320X240 };
enum { ALL = NARROW | FC_RES_848X480 | FC_RES_848X240 | FC_RES_424X240 };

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

static void set_aspect(FcAspect aspect)
{
    uint8_t b[2];
    send(b, fc_aspect_ratio(b, sizeof b, aspect));
}

// An info response: mode byte, single- and double-buffer resolution bits.
typedef struct {
    uint8_t mode, single, twice;
} Info;

static Info info(void)
{
    uint8_t b[1];
    send(b, fc_info(b, sizeof b));
    uint8_t tx[FC_EVENT_MAX_SIZE], rx[FC_EVENT_MAX_SIZE];
    memset(tx, 0xFF, sizeof tx);
    comm_test_transfer(tx, rx, sizeof tx);
    CHECK(rx[0] == 3);   // info
    return (Info){ rx[3], rx[16], rx[17] };
}

static void test_builders(void)
{
    uint8_t b[4];
    CHECK(fc_aspect_ratio(b, sizeof b, FC_ASPECT_16_9) == 2);
    CHECK(b[0] == 0x02 && b[1] == 1);
    CHECK(fc_aspect_ratio(b, sizeof b, FC_ASPECT_4_3) == 2);
    CHECK(b[1] == 0);
    CHECK(fc_aspect_ratio(b, 1, FC_ASPECT_4_3) == -1);
    CHECK(fc_mode_switch(b, sizeof b, FC_MODE_DOUBLE, FC_RESOLUTION_424X240) == 2);
    CHECK(b[1] == 0x25);
}

static void test_wide_resolutions(void)
{
    static const struct {
        FbResolution res;
        int w, h;
    } cases[] = {
        { FB_RES_848X480, 848, 480 },
        { FB_RES_848X240, 848, 240 },
        { FB_RES_424X240, 424, 240 },
    };
    Framebuffer fb = {};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        CHECK(fb_set_mode(&fb, cases[i].res, true));
        CHECK(fb.width == cases[i].w && fb.height == cases[i].h && fb.stride == cases[i].w / 2);
        fb_set_pixel(&fb, (int16_t)(cases[i].w - 1), 0, 7);   // the last column is in bounds
        CHECK(fb_get_pixel(&fb, (int16_t)(cases[i].w - 1), 0) == 7);
    }
    fb_free(&fb);
    CHECK(output_narrow_resolution(FB_RES_848X480) == FB_RES_640X480);
    CHECK(output_narrow_resolution(FB_RES_848X240) == FB_RES_640X240);
    CHECK(output_narrow_resolution(FB_RES_424X240) == FB_RES_320X240);
    CHECK(output_narrow_resolution(FB_RES_320X240) == FB_RES_320X240);
}

// The output alone: what each shape offers, and when 4:3 is refused.
static void test_output_aspect(void)
{
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);   // a fresh card
    CHECK(output_resolutions() == NARROW);
    CHECK(output_set_aspect(OUTPUT_ASPECT_16_9));   // before output_start too
    CHECK(output_resolutions() == ALL);
    SysInfo si;
    sysinfo_get(&si);
    CHECK(si.resolutions_single == ALL && si.resolutions_double == ALL);

    Framebuffer fb = {};
    CHECK(fb_set_mode(&fb, FB_RES_848X240, false));
    CHECK(output_start(&fb));
    CHECK(!output_set_aspect(OUTPUT_ASPECT_4_3));   // a 16:9 resolution is shown
    CHECK(output_aspect() == OUTPUT_ASPECT_16_9);
    CHECK(!output_set_aspect((OutputAspect)2));
    CHECK(output_set_mode(FB_RES_640X240, false));
    CHECK(output_set_aspect(OUTPUT_ASPECT_4_3));
    CHECK(output_resolutions() == NARROW);
    output_stop();
    fb_free(&fb);
}

static void test_aspect_command(void)
{
    start_card();
    Info i = info();
    CHECK(i.single == NARROW && i.twice == NARROW);

    // 4:3 monitor: the 16:9 resolutions are refused, the mode stays.
    switch_mode(FC_MODE_SINGLE, FC_RESOLUTION_848X480);
    CHECK(card.width == 640 && info().mode == 0x10);

    // 16:9: all six, single and double buffer (848x480 double fits the Pico 2 too).
    set_aspect(FC_ASPECT_16_9);
    i = info();
    CHECK(i.single == ALL && i.twice == ALL);
    switch_mode(FC_MODE_DOUBLE, FC_RESOLUTION_848X480);
    CHECK(card.width == 848 && card.height == 480 && fb_is_double(&card));
    CHECK(info().mode == 0x23);
    switch_mode(FC_MODE_SINGLE, FC_RESOLUTION_424X240);
    CHECK(card.width == 424 && info().mode == 0x15);

    // Back to 4:3 is refused while a 16:9 resolution shows; reserved values too.
    set_aspect(FC_ASPECT_4_3);
    CHECK(output_aspect() == OUTPUT_ASPECT_16_9 && card.width == 424);
    send((const uint8_t[]){ 0x02, 2 }, 2);
    CHECK(output_aspect() == OUTPUT_ASPECT_16_9);

    // Pillar mode: a 4:3 resolution on the 16:9 monitor. Changing the shape
    // leaves the framebuffer and its picture alone.
    switch_mode(FC_MODE_SINGLE, FC_RESOLUTION_640X480);
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, 9));
    uint8_t *pixels = card.pixels;
    set_aspect(FC_ASPECT_4_3);
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);
    CHECK(card.pixels == pixels && card.width == 640 && fb_get_pixel(&card, 639, 479) == 9);
    set_aspect(FC_ASPECT_16_9);
    CHECK(card.pixels == pixels && fb_get_pixel(&card, 0, 0) == 9);
    CHECK(info().mode == 0x10);
    stop_card();
}

// Allowed in terminal mode, like the mode switch.
static void test_aspect_in_terminal_mode(void)
{
    start_card();
    switch_mode(FC_MODE_TERMINAL, FC_RESOLUTION_640X480);
    CHECK(info().mode >> 4 == 0);
    set_aspect(FC_ASPECT_16_9);
    CHECK(output_aspect() == OUTPUT_ASPECT_16_9);
    CHECK(info().single == ALL);
    set_aspect(FC_ASPECT_4_3);
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);
    stop_card();
}

int main(void)
{
    test_builders();
    test_wide_resolutions();
    test_output_aspect();
    test_aspect_command();
    test_aspect_in_terminal_mode();
    return check_exit_code();
}
