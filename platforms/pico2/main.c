// Pico 2 firmware: starts in terminal mode (UART0, GP0/GP1) on VGA. Core 1 runs the video
// and the USB input; core 0 runs the SPI commands. GPIO10 held low at power-on
// starts the demo instead, with no host needed.
#include "bench.h"
#include "comm/comm.h"
#include "demo/demo.h"
#include "framebuffer/framebuffer.h"
#include "input/input.h"
#include "output/output.h"

#include <pico/flash.h>
#include <pico/multicore.h>
#include <pico/stdlib.h>
#include <stdio.h>

static Framebuffer fb;

enum { DEMO_PIN = 10 };   // low at start = run the demo (pulled up inside)

// Nothing useful can run without video: report the reason over and over,
// since output printed before the host opens the serial port is lost.
[[noreturn]] static void fail(const char *why)
{
    for (;;) {
        fprintf(stderr, "fortuna: %s\n", why);
        sleep_ms(1000);
    }
}

// Read once at start: the pull-up needs a moment to charge the pin.
static bool demo_pin_low(void)
{
    gpio_init(DEMO_PIN);
    gpio_set_dir(DEMO_PIN, GPIO_IN);
    gpio_pull_up(DEMO_PIN);
    sleep_us(100);
    bool low = !gpio_get(DEMO_PIN);
    gpio_disable_pulls(DEMO_PIN);   // leave it as found once read
    return low;
}

// Core 1: the video interrupt and the USB host are installed on the core that
// starts them, so both start here, and so does the flash lockout handler. Tells core 0 whether the video runs.
static void core1_main(void)
{
    if (!output_start(&fb)) {
        multicore_fifo_push_blocking(0);
        return;
    }
    if (!input_start(&fb))
        fprintf(stderr, "fortuna: running without USB input (see the message above)\n");
    // Saving the settings writes flash: core 0 pauses this core meanwhile.
    if (!flash_safe_execute_core_init())
        fprintf(stderr, "fortuna: settings can't be saved (flash lockout not set up)\n");
    multicore_fifo_push_blocking(1);
    for (;;) {
        output_frame();
        input_poll();
    }
}

int main(void)
{
    stdio_init_all();

    if (!fb_set_mode(&fb, FB_RES_640X480, false))
        fail("cannot allocate 640x480 framebuffer");
    multicore_launch_core1(core1_main);
    if (multicore_fifo_pop_blocking() == 0)
        fail("cannot start VGA output (see the message above)");
    if (!comm_init(&fb))
        fail("cannot start SPI communication (see the message above)");
#if FORTUNA_BENCH
    bench_run();
#endif
    if (demo_pin_low())
        demo_start(&fb);
    else
        comm_start_terminal();

    for (;;)
        comm_poll();
}
