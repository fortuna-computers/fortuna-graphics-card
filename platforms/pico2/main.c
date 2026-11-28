// Pico 2 firmware, walking skeleton: draws the test picture and shows it on
// VGA. Core 1 runs the video (started by output_start); core 0 runs the
// SPI commands.
#include "comm/comm.h"
#include "framebuffer/framebuffer.h"
#include "output/output.h"
#include "skeleton/skeleton.h"

#include <pico/stdlib.h>
#include <stdio.h>

static Framebuffer fb;

// Nothing useful can run without video: report the reason over and over,
// since output printed before the host opens the serial port is lost.
[[noreturn]] static void fail(const char *why)
{
    for (;;) {
        printf("fortuna: %s\n", why);
        sleep_ms(1000);
    }
}

int main(void)
{
    stdio_init_all();

    if (!fb_init(&fb, 640, 480))
        fail("cannot allocate 640x480 framebuffer");
    skeleton_draw(&fb);
    if (!output_start(&fb))
        fail("cannot start VGA output (see the message above)");
    if (!comm_init())
        fail("cannot start SPI communication (see the message above)");

    for (;;)
        comm_poll();
}
