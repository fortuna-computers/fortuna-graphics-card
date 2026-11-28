// fortuna-host: talks to the card over Linux spidev (the bench Raspberry Pi).
// Skeleton for now: sends an info query and prints the decoded reply.
//
//   fortuna-host [-d /dev/spidev0.0] [-s HZ] info
//
// SPI mode 3. The busy and interrupt pins are not wired yet, so the reply is
// read by polling with 0xFF idle bytes.

// ioctl, usleep and friends are outside strict C23.
#define _DEFAULT_SOURCE

#include "fortuna_client.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/spi/spidev.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

enum {
    DEFAULT_SPEED_HZ = 1000000,   // conservative for jumper wires; the card takes up to 10 MHz
    READ_CHUNK = 32,
    READ_ATTEMPTS = 100,          // about 100 ms
};

static int spi_fd = -1;
static uint32_t speed_hz = DEFAULT_SPEED_HZ;

static bool spi_open(const char *device)
{
    spi_fd = open(device, O_RDWR);
    if (spi_fd < 0) {
        fprintf(stderr, "fortuna-host: cannot open %s: %s\n", device, strerror(errno));
        return false;
    }
    uint8_t mode = SPI_MODE_3;
    uint8_t bits = 8;
    if (ioctl(spi_fd, SPI_IOC_WR_MODE, &mode) < 0
        || ioctl(spi_fd, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0
        || ioctl(spi_fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed_hz) < 0) {
        fprintf(stderr, "fortuna-host: cannot configure %s: %s\n", device, strerror(errno));
        return false;
    }
    return true;
}

// One full-duplex transfer: n bytes out, n bytes back.
static bool spi_transfer(const uint8_t *tx, uint8_t *rx, size_t n)
{
    struct spi_ioc_transfer t = {
        .tx_buf = (unsigned long)tx,
        .rx_buf = (unsigned long)rx,
        .len = (uint32_t)n,
        .speed_hz = speed_hz,
        .bits_per_word = 8,
    };
    if (ioctl(spi_fd, SPI_IOC_MESSAGE(1), &t) < 0) {
        fprintf(stderr, "fortuna-host: SPI transfer failed: %s\n", strerror(errno));
        return false;
    }
    return true;
}

// Sends cmd, then clocks idle bytes until an event of the wanted type
// arrives. Other events are printed and skipped.
static bool command_and_wait(const uint8_t *cmd, size_t len, FcEventType wanted, FcEvent *out)
{
    FcParser parser;
    fc_parser_init(&parser);
    uint8_t rx[READ_CHUNK];
    uint8_t idle[READ_CHUNK];
    memset(idle, 0xFF, sizeof idle);

    // The card may have events queued already; they come back during cmd.
    const uint8_t *tx = cmd;
    size_t n = len;
    for (int attempt = 0; attempt < READ_ATTEMPTS; attempt++) {
        if (!spi_transfer(tx, rx, n))
            return false;
        for (size_t i = 0; i < n; i++) {
            if (!fc_parser_feed(&parser, rx[i], out))
                continue;
            if (out->type == wanted)
                return true;
            if (out->type == FC_EV_ERROR)
                fprintf(stderr, "fortuna-host: unexpected byte 0x%02X (stream out of sync?)\n",
                        out->error_byte);
            else
                fprintf(stderr, "fortuna-host: skipping event of type %d\n", out->type);
        }
        tx = idle;
        n = sizeof idle;
        usleep(1000);
    }
    fprintf(stderr, "fortuna-host: no reply from the card (wiring, SPI mode, or firmware?)\n");
    return false;
}

static const char *output_name(uint8_t type)
{
    switch (type) {
    case FC_OUTPUT_VGA:      return "VGA";
    case FC_OUTPUT_DVI:      return "DVI";
    case FC_OUTPUT_EMULATOR: return "emulator";
    default:                 return "unknown";
    }
}

static void print_resolutions(const char *label, uint8_t bits)
{
    printf("%-22s", label);
    if (bits == 0)
        printf(" none");
    if (bits & FC_RES_640X480)
        printf(" 640x480");
    if (bits & FC_RES_640X240)
        printf(" 640x240");
    if (bits & FC_RES_320X240)
        printf(" 320x240");
    printf("\n");
}

static bool run_info(void)
{
    uint8_t cmd[8];
    int len = fc_info(cmd, sizeof cmd);
    FcEvent ev;
    if (len < 0 || !command_and_wait(cmd, (size_t)len, FC_EV_INFO, &ev))
        return false;

    const FcInfo *i = &ev.info;
    printf("protocol version      %u%s\n", i->protocol_version,
           i->protocol_version == FC_PROTOCOL_VERSION ? "" : " (this tool speaks another version!)");
    printf("mode / resolution     %u / %u\n", i->mode, i->resolution);
    printf("total memory          %lu bytes\n", (unsigned long)i->total_memory);
    printf("available memory      %lu bytes\n", (unsigned long)i->available_memory);
    printf("largest free block    %lu bytes\n", (unsigned long)i->largest_free_block);
    print_resolutions("single buffer", i->resolutions_single);
    print_resolutions("double buffer", i->resolutions_double);
    printf("keyboard / mouse      %s / %s\n", i->keyboard_connected ? "yes" : "no",
           i->mouse_connected ? "yes" : "no");
    printf("output                %s\n", output_name(i->output_type));
    printf("max SPI clock         %u MHz\n", i->max_spi_clock_mhz);
    return true;
}

static void usage(void)
{
    fprintf(stderr, "usage: fortuna-host [-d /dev/spidev0.0] [-s HZ] info\n");
}

int main(int argc, char **argv)
{
    const char *device = "/dev/spidev0.0";
    int opt;
    while ((opt = getopt(argc, argv, "d:s:")) != -1) {
        switch (opt) {
        case 'd':
            device = optarg;
            break;
        case 's':
            speed_hz = (uint32_t)strtoul(optarg, nullptr, 10);
            break;
        default:
            usage();
            return EXIT_FAILURE;
        }
    }
    if (optind != argc - 1 || strcmp(argv[optind], "info") != 0) {
        usage();
        return EXIT_FAILURE;
    }
    if (!spi_open(device))
        return EXIT_FAILURE;
    bool ok = run_info();
    close(spi_fd);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
