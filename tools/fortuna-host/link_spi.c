// SPI link: Linux spidev, mode 3. The card's busy, interrupt, resync and
// VSync pins are not read or driven from the Pi yet, so the link has no
// resync or wait_vsync, and the host must not outrun the card.

// ioctl and friends are outside strict C23.
#define _DEFAULT_SOURCE

#include "link.h"

#include <stdio.h>

#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <linux/spi/spidev.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int spi_fd = -1;
static uint32_t spi_speed_hz;

static bool spi_transfer(const uint8_t *tx, uint8_t *rx, size_t n)
{
    struct spi_ioc_transfer t = {
        .tx_buf = (unsigned long)tx,
        .rx_buf = (unsigned long)rx,
        .len = (uint32_t)n,
        .speed_hz = spi_speed_hz,
        .bits_per_word = 8,
    };
    if (ioctl(spi_fd, SPI_IOC_MESSAGE(1), &t) < 0) {
        fprintf(stderr, "spi: transfer of %zu bytes failed: %s\n", n, strerror(errno));
        return false;
    }
    return true;
}

static void spi_close(void)
{
    close(spi_fd);
    spi_fd = -1;
}

bool link_spi_open(const char *device, uint32_t speed_hz, Link *link)
{
    spi_fd = open(device, O_RDWR);
    if (spi_fd < 0) {
        fprintf(stderr, "spi: cannot open %s: %s\n", device, strerror(errno));
        return false;
    }
    uint8_t mode = SPI_MODE_3;
    uint8_t bits = 8;
    if (ioctl(spi_fd, SPI_IOC_WR_MODE, &mode) < 0
        || ioctl(spi_fd, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0
        || ioctl(spi_fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed_hz) < 0) {
        fprintf(stderr, "spi: cannot configure %s: %s\n", device, strerror(errno));
        spi_close();
        return false;
    }
    spi_speed_hz = speed_hz;
    *link = (Link){ .name = device, .transfer = spi_transfer, .close = spi_close };
    printf("spi: %s, mode 3, %lu Hz\n", device, (unsigned long)speed_hz);
    return true;
}
#else
bool link_spi_open(const char *device, uint32_t speed_hz, Link *link)
{
    (void)speed_hz;
    (void)link;
    fprintf(stderr, "spi: %s: SPI needs Linux spidev\n", device);
    return false;
}
#endif
