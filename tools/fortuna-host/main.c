// fortuna-host: drives the card and runs the skeleton sequence (skeleton.c)
// against it, over SPI on the bench Pi or over TCP to the visual emulator.
//
//   fortuna-host --tcp [HOST[:PORT]]          default localhost:5550
//   fortuna-host --spi [DEVICE] [--speed HZ]  default /dev/spidev0.0, 1.2 MHz
//   either one with [--animate SECONDS]       default 10, 0 skips the animations
//                   [--mouse SECONDS]         default 10, 0 skips the mouse step
#include "link.h"
#include "skeleton.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_SPEED_HZ = 1200000,   // the card's advertised maximum (info query)
    DEFAULT_ANIMATE_SECONDS = 10,
    DEFAULT_MOUSE_SECONDS = 10,
};

static void usage(void)
{
    fprintf(stderr,
            "usage: fortuna-host --tcp [HOST[:PORT]]          (default localhost:5550)\n"
            "       fortuna-host --spi [DEVICE] [--speed HZ]  (default /dev/spidev0.0, 1.2 MHz)\n"
            "       either one with [--animate SECONDS]       (default 10, 0 skips the animations)\n"
            "                       [--mouse SECONDS]         (default 10, 0 skips the mouse step)\n");
}

// Optional value after a switch: the next argument unless it is a switch.
static const char *optional(int argc, char **argv, int *i, const char *fallback)
{
    if (*i + 1 < argc && strncmp(argv[*i + 1], "--", 2) != 0)
        return argv[++*i];
    return fallback;
}

int main(int argc, char **argv)
{
    const char *tcp = nullptr;
    const char *spi = nullptr;
    unsigned long speed = DEFAULT_SPEED_HZ;
    long animate = DEFAULT_ANIMATE_SECONDS;
    long mouse = DEFAULT_MOUSE_SECONDS;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--tcp") == 0) {
            tcp = optional(argc, argv, &i, "localhost:5550");
        } else if (strcmp(argv[i], "--spi") == 0) {
            spi = optional(argc, argv, &i, "/dev/spidev0.0");
        } else if (strcmp(argv[i], "--speed") == 0 && i + 1 < argc) {
            char *end;
            speed = strtoul(argv[++i], &end, 10);
            if (*end != '\0' || speed == 0) {
                fprintf(stderr, "fortuna-host: bad speed '%s'\n", argv[i]);
                return EXIT_FAILURE;
            }
        } else if (strcmp(argv[i], "--animate") == 0 && i + 1 < argc) {
            char *end;
            animate = strtol(argv[++i], &end, 10);
            if (*end != '\0' || animate < 0 || animate > 3600) {
                fprintf(stderr, "fortuna-host: bad animation time '%s' (0..3600 seconds)\n", argv[i]);
                return EXIT_FAILURE;
            }
        } else if (strcmp(argv[i], "--mouse") == 0 && i + 1 < argc) {
            char *end;
            mouse = strtol(argv[++i], &end, 10);
            if (*end != '\0' || mouse < 0 || mouse > 3600) {
                fprintf(stderr, "fortuna-host: bad mouse time '%s' (0..3600 seconds)\n", argv[i]);
                return EXIT_FAILURE;
            }
        } else {
            usage();
            return EXIT_FAILURE;
        }
    }
    if ((tcp == nullptr) == (spi == nullptr)) {
        usage();
        return EXIT_FAILURE;
    }

    setvbuf(stdout, nullptr, _IOLBF, 0);
    Link link;
    bool open = tcp != nullptr ? link_tcp_open(tcp, &link)
                               : link_spi_open(spi, (uint32_t)speed, &link);
    if (!open)
        return EXIT_FAILURE;
    bool ok = skeleton_run(&link, (int)animate, (int)mouse);
    link.close();
    printf("\n%s\n", ok ? "skeleton done" : "skeleton FAILED");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
