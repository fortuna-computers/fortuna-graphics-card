// Walking-skeleton test: the host skeleton's test picture (sent as drawing
// commands through the test emulator, as fortuna-host does) lands in the
// framebuffer, pixel packing is right, and the test emulator can capture PNG
// and hex text.
#include "check.h"
#include "reference.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"
#include "output/output.h"
#include "output_test.h"
#include "gui_picture.h"
#include "picture.h"

#include <string.h>

static void test_pixel_packing(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 4, 2));
    CHECK(fb.stride == 2);
    fb_set_pixel(&fb, 0, 0, 0xA);
    fb_set_pixel(&fb, 1, 0, 0x5);
    fb_set_pixel(&fb, 3, 1, 0xF);
    CHECK(fb.pixels[0] == 0xA5); // first pixel in the high nibble
    CHECK(fb.pixels[3] == 0x0F);
    CHECK(fb_get_pixel(&fb, 0, 0) == 0xA);
    CHECK(fb_get_pixel(&fb, 1, 0) == 0x5);
    fb_free(&fb);
}

static void test_odd_width(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 3, 1));
    CHECK(fb.stride == 2);
    fb_set_pixel(&fb, 2, 0, 7);
    CHECK(fb_get_pixel(&fb, 2, 0) == 7);
    fb_free(&fb);
}

static void test_out_of_bounds(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 4, 2));
    fb_set_pixel(&fb, -1, 0, 15);
    fb_set_pixel(&fb, 4, 0, 15);
    fb_set_pixel(&fb, 0, 2, 15);
    for (int i = 0; i < fb.stride * fb.height; i++)
        CHECK(fb.pixels[i] == 0);
    CHECK(fb_get_pixel(&fb, -1, -1) == 0);
    fb_free(&fb);
}

static void test_bad_sizes(void)
{
    Framebuffer fb = {};
    CHECK(!fb_init(&fb, 0, 10));
    CHECK(!fb_init(&fb, 10, -1));
    CHECK(!fb_init(&fb, FB_MAX_WIDTH + 1, 480));
    CHECK(fb.pixels == nullptr);
}

static void test_skeleton_picture(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, PICTURE_WIDTH, PICTURE_HEIGHT));
    CHECK(comm_init(&fb));
    uint8_t cmd[4096];
    int len = picture_build(cmd, sizeof cmd);
    CHECK(len > 0);
    if (len > 0)
        comm_test_transfer(cmd, nullptr, (size_t)len);
    CHECK(picture_build(cmd, (size_t)len - 1) == -1);
    for (int color = 0; color < 16; color++)
        CHECK(fb_get_pixel(&fb, color * 40 + 20, 100) == color);
    CHECK(fb_get_pixel(&fb, 0, 300) == 15);   // border
    CHECK(fb_get_pixel(&fb, 639, 479) == 15);
    CHECK(fb_get_pixel(&fb, 10, 250) == 14);  // diagonal
    CHECK(fb_get_pixel(&fb, 300, 400) == 0);   // empty spot
    CHECK(fb_get_pixel(&fb, 256, 259) == 12); // sprite shaft (image 0x29)
    CHECK(reference_match(&fb, "skeleton"));

    CHECK(output_start(&fb));
    CHECK(output_frame());
    CHECK(output_test_save_png("skeleton.png"));
    CHECK(output_test_save_hex("skeleton.txt"));
    output_stop();

    FILE *hex = fopen("skeleton.txt", "r");
    CHECK(hex != nullptr);
    if (hex != nullptr) {
        char line[700];
        CHECK(fgets(line, sizeof line, hex) != nullptr); // row 0: border
        CHECK(strspn(line, "f") == 640);
        CHECK(fgets(line, sizeof line, hex) != nullptr); // row 1: bars
        CHECK(line[0] == 'f' && line[1] == '0' && line[60] == '1' && line[620] == 'f');
        fclose(hex);
    }
    comm_stop();
    fb_free(&fb);
}

// The skeleton's GUI step: its picture after entering GUI mode, through
// the test emulator, compared with tests/reference/skeleton_gui.png.
static void test_skeleton_gui_picture(void)
{
    Framebuffer fb = {};
    CHECK(fb_set_mode(&fb, FB_RES_640X480, false));
    CHECK(output_start(&fb));
    CHECK(comm_init(&fb));
    uint8_t cmd[4096];
    int len = fc_mode_switch(cmd, sizeof cmd, FC_MODE_GUI, FC_RESOLUTION_640X480);
    comm_test_transfer(cmd, nullptr, (size_t)len);
    len = gui_picture_build(cmd, sizeof cmd);
    CHECK(len > 0);
    if (len > 0)
        comm_test_transfer(cmd, nullptr, (size_t)len);
    CHECK(gui_picture_build(cmd, (size_t)len - 1) == -1);
    CHECK(fb_get_pixel(&fb, 380, 80) == 0);      // the game window: not swapped in yet
    CHECK(output_frame());                       // the VSync the swap waits for
    uint8_t idle = 0xFF;
    comm_test_transfer(&idle, nullptr, 1);
    CHECK(fb_get_pixel(&fb, 390, 74) == 9);      // bands scrolled up 8 rows
    CHECK(fb_get_pixel(&fb, 380, 135) == 4);     // red came in below
    CHECK(fb_get_pixel(&fb, 5, 470) == 1);       // the desktop
    CHECK(fb_get_pixel(&fb, 45, 230) == 7);      // window 1's corner, outside the disc
    CHECK(fb_get_pixel(&fb, 190, 140) == 2);     // the disc
    CHECK(fb_get_pixel(&fb, 560, 450) == 14);    // the popup, moved (copied)
    CHECK(fb_get_pixel(&fb, 480, 300) == 15);    // window 2, repainted where it was
    CHECK(fb_get_pixel(&fb, 260, 110) == 11);    // window 6, resized and repainted
    CHECK(fb_get_pixel(&fb, 60, 200) == 2);      // repainted after the passing window
    CHECK(fb_get_pixel(&fb, 180, 55) == 11);     // window 5 raised over window 6's title bar
    CHECK(reference_match(&fb, "skeleton_gui"));
    comm_stop();
    output_stop();
    fb_free(&fb);
}

int main(void)
{
    test_pixel_packing();
    test_odd_width();
    test_out_of_bounds();
    test_bad_sizes();
    test_skeleton_picture();
    test_skeleton_gui_picture();
    return check_exit_code();
}
