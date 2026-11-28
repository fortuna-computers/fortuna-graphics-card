// Visual emulator (SDL3). The main thread plays Core 1 (video; SDL3 wants the
// window there); a second thread plays Core 0 (communication and drawing).
//
// Starts with a black screen and waits for a host (e.g. fortuna-host --tcp).
// Prints every command it runs unless --quiet.
//
//   fortuna-sdl [--port N] [--no-spi-limit] [--quiet]
#include "comm/comm.h"
#include "comm/dispatch.h"
#include "comm_sdl.h"
#include "framebuffer/framebuffer.h"
#include "output/output.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static SDL_AtomicInt quit;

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
    bool rate_limit = true;
    bool trace = true;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-spi-limit") == 0) {
            rate_limit = false;
        } else if (strcmp(argv[i], "--quiet") == 0) {
            trace = false;
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            char *end;
            long n = strtol(argv[++i], &end, 10);
            if (*end != '\0' || n < 1 || n > 65535) {
                fprintf(stderr, "fortuna: bad port '%s'\n", argv[i]);
                return false;
            }
            port = (uint16_t)n;
        } else {
            fprintf(stderr, "usage: fortuna-sdl [--port N] [--no-spi-limit] [--quiet]\n");
            return false;
        }
    }
    comm_sdl_configure(port, rate_limit);
    dispatch_set_trace(trace);
    return true;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);   // logs show up at once, even piped
    if (!parse_args(argc, argv))
        return EXIT_FAILURE;

    Framebuffer fb;
    if (!fb_init(&fb, 640, 480)) {
        fprintf(stderr, "fortuna: cannot allocate 640x480 framebuffer\n");
        return EXIT_FAILURE;
    }
    if (!output_start(&fb)) {
        fb_free(&fb);
        return EXIT_FAILURE;
    }
    if (!comm_init(&fb)) {
        output_stop();
        fb_free(&fb);
        return EXIT_FAILURE;
    }
    SDL_Thread *core0 = SDL_CreateThread(core0_main, "core0", nullptr);
    if (core0 == nullptr) {
        fprintf(stderr, "fortuna: cannot start the Core 0 thread: %s\n", SDL_GetError());
        SDL_SetAtomicInt(&quit, 1);
    }

    while (!SDL_GetAtomicInt(&quit) && output_frame())
        ;

    SDL_SetAtomicInt(&quit, 1);
    if (core0 != nullptr)
        SDL_WaitThread(core0, nullptr);
    comm_stop();
    output_stop();
    fb_free(&fb);
    return EXIT_SUCCESS;
}
