// Visual emulator (SDL3). The main thread plays Core 1 (video; SDL3 wants the
// window there); a second thread plays Core 0 (communication and drawing).
//
// Starts with a black screen and waits for a host (e.g. fortuna-host --tcp).
// Prints every command it runs unless --quiet. Runs at about the Pico's
// speed: SPI at --spi-hz (default 1.2 MHz, the advertised maximum) and drawing time
// per pixel; --no-spi-limit runs everything at PC speed. --bell rings the
// audible bell once at start, to check the sound. --scale sets the window
// size (default 2 = 1280x960, fractional allowed); Ctrl+Shift+F12 saves a
// screenshot in --screenshot-dir (default: the current directory). --demo
// starts the demo (0xF0) at once, as if a host had sent it.
//
//   fortuna-sdl [--port N] [--spi-hz HZ] [--no-spi-limit] [--quiet] [--bell]
//               [--scale S] [--screenshot-dir DIR] [--demo]
#include "comm/comm.h"
#include "comm/dispatch.h"
#include "comm_sdl.h"
#include "demo/demo.h"
#include "framebuffer/framebuffer.h"
#include "input/input.h"
#include "output/output.h"
#include "output_sdl.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static SDL_AtomicInt quit;
static bool bell_at_start;
static bool demo_at_start;

static int core0_main(void *unused)
{
    (void)unused;
    while (!SDL_GetAtomicInt(&quit))
        comm_poll();
    return 0;
}

static bool parse_args(int argc, char **argv)
{
    uint16_t port = COMM_TCP_DEFAULT_PORT;
    bool timing = true;
    uint32_t spi_hz = COMM_SDL_DEFAULT_SPI_HZ;
    bool trace = true;
    float scale = OUTPUT_SDL_DEFAULT_SCALE;
    const char *screenshot_dir = ".";
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-spi-limit") == 0) {
            timing = false;
        } else if (strcmp(argv[i], "--quiet") == 0) {
            trace = false;
        } else if (strcmp(argv[i], "--bell") == 0) {
            bell_at_start = true;
        } else if (strcmp(argv[i], "--demo") == 0) {
            demo_at_start = true;
        } else if (strcmp(argv[i], "--spi-hz") == 0 && i + 1 < argc) {
            char *end;
            unsigned long n = strtoul(argv[++i], &end, 10);
            if (*end != '\0' || n < 1000 || n > 100000000) {
                fprintf(stderr, "fortuna: bad SPI clock '%s' (1000..100000000 Hz)\n", argv[i]);
                return false;
            }
            spi_hz = (uint32_t)n;
        } else if (strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            char *end;
            float n = strtof(argv[++i], &end);
            if (*end != '\0' || !(n >= OUTPUT_SDL_MIN_SCALE && n <= OUTPUT_SDL_MAX_SCALE)) {
                fprintf(stderr, "fortuna: bad scale '%s' (%g..%g)\n", argv[i],
                        (double)OUTPUT_SDL_MIN_SCALE, (double)OUTPUT_SDL_MAX_SCALE);
                return false;
            }
            scale = n;
        } else if (strcmp(argv[i], "--screenshot-dir") == 0 && i + 1 < argc) {
            screenshot_dir = argv[++i];
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            char *end;
            long n = strtol(argv[++i], &end, 10);
            if (*end != '\0' || n < 1 || n > 65535) {
                fprintf(stderr, "fortuna: bad port '%s'\n", argv[i]);
                return false;
            }
            port = (uint16_t)n;
        } else {
            fprintf(stderr, "usage: fortuna-sdl [--port N] [--spi-hz HZ] [--no-spi-limit] [--quiet] "
                            "[--bell]\n"
                            "                   [--scale S] [--screenshot-dir DIR] [--demo]\n");
            return false;
        }
    }
    comm_sdl_configure(port, timing, spi_hz);
    output_sdl_configure(scale, screenshot_dir);
    dispatch_set_trace(trace);
    return true;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);   // logs show up at once, even piped
    if (!parse_args(argc, argv))
        return EXIT_FAILURE;

    Framebuffer fb = {};
    if (!fb_set_mode(&fb, FB_RES_640X480, false)) {
        fprintf(stderr, "fortuna: cannot allocate 640x480 framebuffer\n");
        return EXIT_FAILURE;
    }
    if (!output_start(&fb)) {
        fb_free(&fb);
        return EXIT_FAILURE;
    }
    if (!input_start(&fb))
        fprintf(stderr, "fortuna: running without mouse input\n");
    if (bell_at_start)
        output_bell();
    if (!comm_init(&fb)) {
        output_stop();
        fb_free(&fb);
        return EXIT_FAILURE;
    }
    if (demo_at_start)
        demo_start(&fb);
    SDL_Thread *core0 = SDL_CreateThread(core0_main, "core0", nullptr);
    if (core0 == nullptr) {
        fprintf(stderr, "fortuna: cannot start the Core 0 thread: %s\n", SDL_GetError());
        SDL_SetAtomicInt(&quit, 1);
    }

    while (!SDL_GetAtomicInt(&quit) && output_frame())
        input_poll();

    SDL_SetAtomicInt(&quit, 1);
    if (core0 != nullptr)
        SDL_WaitThread(core0, nullptr);
    comm_stop();
    output_stop();
    fb_free(&fb);
    return EXIT_SUCCESS;
}
