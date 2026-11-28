// Output interface (task 3.1) on the test emulator: supported resolutions
// and the bell. VSync and mode switches are in test_modes.c.
#include "check.h"

#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"
#include "output/output.h"
#include "output_test.h"
#include "sysinfo/sysinfo.h"

static void test_resolutions(void)
{
    // Callable before output_start; the test emulator shows every resolution.
    CHECK(output_resolutions() == (FC_RES_640X480 | FC_RES_640X240 | FC_RES_320X240));
    // The bits are FbResolution numbers, as the info query reports them.
    CHECK(output_resolutions() & 1u << FB_RES_640X480);
    CHECK(output_resolutions() & 1u << FB_RES_320X240);
    CHECK((output_resolutions() & 1u << FB_RES_COUNT) == 0);

    SysInfo info;
    sysinfo_get(&info);
    CHECK(info.resolutions_single == output_resolutions());
    CHECK(info.resolutions_double == output_resolutions());
}

static void test_bell(void)
{
    Framebuffer fb = {};
    CHECK(fb_set_mode(&fb, FB_RES_320X240, false));
    CHECK(output_start(&fb));
    CHECK(output_test_bell_count() == 0);
    output_bell();
    output_bell();   // during a beep: starts over, still counted
    CHECK(output_test_bell_count() == 2);
    CHECK(output_frame());
    CHECK(output_test_bell_count() == 2);   // frames don't ring it
    output_stop();

    // A new start resets the count.
    CHECK(output_start(&fb));
    CHECK(output_test_bell_count() == 0);
    output_stop();
    fb_free(&fb);
}

int main(void)
{
    test_resolutions();
    test_bell();
    return check_exit_code();
}
