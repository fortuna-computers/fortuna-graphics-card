// Visual emulator (SDL3). The main thread plays Core 1 (video; SDL3 wants the
// window there); a second thread plays Core 0 (communication and drawing).
//
// Starts in terminal mode, like the card at power-up: the UART is TCP port
// --uart-port (default 5551; fortuna-term --tcp localhost:5551 puts a shell
// on it), paced at the setup menu's UART speed; --baud sets that speed at
// start (one of the menu's, shown there and saved with it). Waits for an SPI host (e.g.
// fortuna-host --tcp) on --port. Prints every command it runs unless --quiet. Runs at about the Pico's
// speed: SPI at --spi-hz (default 1.2 MHz, the advertised maximum) and drawing time
// per pixel; --no-spi-limit runs everything at PC speed. --bell rings the
// audible bell once at start, to check the sound. --scale sets the window
// size (default 2 = 1280x960, fractional allowed); the picture is softened
// horizontally like a VGA monitor's, --sharp shows crisp pixels instead.
// Ctrl+Shift+F11 saves a screenshot in --screenshot-dir (default: the current directory). --demo
// starts the demo (0xF0) at once, as if a host had sent it. --no-edid plays a
// monitor that doesn't answer for EDID (the demo's Monitor page). The setup menu's
// settings are saved in --config (default: fortuna.cfg in the current
// directory), the emulator's flash.
//
//   fortuna-sdl [--port N] [--uart-port N] [--baud N] [--spi-hz HZ] [--no-spi-limit]
//               [--quiet] [--bell] [--scale S] [--sharp] [--screenshot-dir DIR] [--demo]
//               [--config FILE] [--no-edid]
#include "comm/comm.h"
#include "comm/dispatch.h"
#include "comm_sdl.h"
#include "config/file/config_storage_file.h"
#include "demo/demo.h"
#include "framebuffer/framebuffer.h"
#include "input/input.h"
#include "output/emulator/edid_emulator.h"
#include "output/output.h"
#include "output_sdl.h"
#include "terminal/setup.h"
#include "terminal/terminal.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static SDL_AtomicInt quit;
static bool bell_at_start;
static bool demo_at_start;
static uint32_t baud_at_start;   // --baud, 0 = the saved setting

static int core0_main(void *unused)
{
    (void)unused;
    // As the card at power-up. On this thread: the mode switch waits for the
    // main thread's next frame.
    if (!demo_at_start && comm_start_terminal() && baud_at_start != 0) {
        // After the saved settings load, so the setup menu shows this speed.
        TerminalSettings s = *terminal_settings();
        s.baud = baud_at_start;
        terminal_set_settings(&s);
    }
    while (!SDL_GetAtomicInt(&quit))
        comm_poll();
    return 0;
}

static bool parse_port(const char *arg, uint16_t *port)
{
    char *end;
    long n = strtol(arg, &end, 10);
    if (*end != '\0' || n < 1 || n > 65535) {
        fprintf(stderr, "fortuna: bad port '%s'\n", arg);
        return false;
    }
    *port = (uint16_t)n;
    return true;
}

static bool parse_args(int argc, char **argv)
{
    uint16_t port = COMM_TCP_DEFAULT_PORT;
    uint16_t uart_port = COMM_UART_DEFAULT_PORT;
    bool timing = true;
    uint32_t spi_hz = COMM_SDL_DEFAULT_SPI_HZ;
    bool trace = true;
    float scale = OUTPUT_SDL_DEFAULT_SCALE;
    bool sharp = false;
    const char *screenshot_dir = ".";
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-spi-limit") == 0) {
            timing = false;
        } else if (strcmp(argv[i], "--quiet") == 0) {
            trace = false;
        } else if (strcmp(argv[i], "--bell") == 0) {
            bell_at_start = true;
        } else if (strcmp(argv[i], "--sharp") == 0) {
            sharp = true;
        } else if (strcmp(argv[i], "--demo") == 0) {
            demo_at_start = true;
        } else if (strcmp(argv[i], "--no-edid") == 0) {
            edid_emulator_set_answers(false);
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
        } else if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            config_storage_file_set_path(argv[++i]);
        } else if (strcmp(argv[i], "--screenshot-dir") == 0 && i + 1 < argc) {
            screenshot_dir = argv[++i];
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            if (!parse_port(argv[++i], &port))
                return false;
        } else if (strcmp(argv[i], "--uart-port") == 0 && i + 1 < argc) {
            if (!parse_port(argv[++i], &uart_port))
                return false;
        } else if (strcmp(argv[i], "--baud") == 0 && i + 1 < argc) {
            char *end;
            unsigned long n = strtoul(argv[++i], &end, 10);
            if (*end != '\0' || n > UINT32_MAX || !setup_baud_ok((uint32_t)n)) {
                fprintf(stderr, "fortuna: bad baud rate '%s' (one of the setup menu's: 9600, 19200, "
                                "38400, 57600, 115200, 230400, 460800, 921600)\n", argv[i]);
                return false;
            }
            baud_at_start = (uint32_t)n;
        } else {
            fprintf(stderr, "usage: fortuna-sdl [--port N] [--uart-port N] [--baud N] [--spi-hz HZ]\n"
                            "                   [--no-spi-limit] [--quiet] [--bell] [--scale S] [--sharp]\n"
                            "                   [--screenshot-dir DIR] [--demo] [--config FILE] [--no-edid]\n");
            return false;
        }
    }
    comm_sdl_configure(port, timing, spi_hz, uart_port);
    output_sdl_configure(scale, sharp, screenshot_dir);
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
