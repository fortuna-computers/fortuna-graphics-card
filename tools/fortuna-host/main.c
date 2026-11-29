// fortuna-host: drives the card and runs the skeleton sequence (skeleton.c)
// against it, over SPI on the bench Pi or over TCP to the visual emulator.
// With neither link given it talks to the real card: --spi /dev/spidev0.0.
//
//   fortuna-host --spi [DEVICE] [--speed HZ]  default /dev/spidev0.0, 1.2 MHz
//   fortuna-host --tcp [HOST[:PORT]]          default localhost:5550
//   either one with [--animate SECONDS]       default 10, 0 skips the animations
//                   [--input SECONDS]         default 10, 0 skips the input step
//                   [--demo]                  only start the demo (0xF0), no skeleton
#include "fortuna_client.h"
#include "link.h"
#include "skeleton.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char DEFAULT_SPI_DEVICE[] = "/dev/spidev0.0";

enum {
    DEFAULT_SPEED_HZ = 1200000,   // the card's advertised maximum (info query)
    DEFAULT_ANIMATE_SECONDS = 10,
    DEFAULT_INPUT_SECONDS = 10,
};

static void usage(void)
{
    fprintf(stderr,
            "usage: fortuna-host [--spi [DEVICE]] [--speed HZ] (the card: default /dev/spidev0.0, 1.2 MHz)\n"
            "       fortuna-host --tcp [HOST[:PORT]]           (the emulator: default localhost:5550)\n"
            "       either one with [--animate SECONDS]        (default 10, 0 skips the animations)\n"
            "                       [--input SECONDS]          (default 10, 0 skips the input step)\n"
            "                       [--demo]                   (only start the demo; reset the card to leave it)\n");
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
    long input = DEFAULT_INPUT_SECONDS;
    bool demo = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--tcp") == 0) {
            tcp = optional(argc, argv, &i, "localhost:5550");
        } else if (strcmp(argv[i], "--spi") == 0) {
            spi = optional(argc, argv, &i, DEFAULT_SPI_DEVICE);
        } else if (strcmp(argv[i], "--speed") == 0 && i + 1 < argc) {
            char *end;
            speed = strtoul(argv[++i], &end, 10);
            if (*end != '\0' || speed == 0) {
                fprintf(stderr, "fortuna-host: bad speed '%s'\n", argv[i]);
                return EXIT_FAILURE;
            }
        } else if (strcmp(argv[i], "--demo") == 0) {
            demo = true;
        } else if (strcmp(argv[i], "--animate") == 0 && i + 1 < argc) {
            char *end;
            animate = strtol(argv[++i], &end, 10);
            if (*end != '\0' || animate < 0 || animate > 3600) {
                fprintf(stderr, "fortuna-host: bad animation time '%s' (0..3600 seconds)\n", argv[i]);
                return EXIT_FAILURE;
            }
        } else if (strcmp(argv[i], "--input") == 0 && i + 1 < argc) {
            char *end;
            input = strtol(argv[++i], &end, 10);
            if (*end != '\0' || input < 0 || input > 3600) {
                fprintf(stderr, "fortuna-host: bad input time '%s' (0..3600 seconds)\n", argv[i]);
                return EXIT_FAILURE;
            }
        } else {
            usage();
            return EXIT_FAILURE;
        }
    }
    if (tcp != nullptr && spi != nullptr) {
        usage();
        return EXIT_FAILURE;
    }
    if (tcp == nullptr && spi == nullptr)
        spi = DEFAULT_SPI_DEVICE;   // the real card on the bench Pi

    setvbuf(stdout, nullptr, _IOLBF, 0);
    Link link;
    bool open = tcp != nullptr ? link_tcp_open(tcp, &link)
                               : link_spi_open(spi, (uint32_t)speed, &link);
    if (!open)
        return EXIT_FAILURE;
    if (demo) {
        uint8_t cmd[1], rx[1];
        bool ok = link.transfer(cmd, rx, (size_t)fc_demo(cmd, sizeof cmd));
        link.close();
        printf("%s\n", ok ? "demo started (0xF0): use the card's keyboard and mouse; reset to leave"
                          : "demo FAILED to send");
        return ok ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    bool ok = skeleton_run(&link, (int)animate, (int)input);
    link.close();
    printf("\n%s\n", ok ? "skeleton done" : "skeleton FAILED");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
