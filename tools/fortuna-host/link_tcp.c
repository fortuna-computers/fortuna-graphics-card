// TCP link to the visual emulator, using its framed format (see
// src/comm/sdl/comm_sdl.h): SPI messages both ways, plus IRQ and BUSY pin
// levels from the card. POSIX sockets (Linux, Mac).

// getaddrinfo and friends are outside strict C23.
#define _DEFAULT_SOURCE

#include "link.h"

#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

// Same values as the emulator (comm_sdl.h); duplicated so the host tool
// doesn't depend on card sources.
enum { MSG_SPI = 0x00, MSG_IRQ = 0x01, MSG_BUSY = 0x02, MSG_VSYNC = 0x03 };
enum { HEADER_SIZE = 3, MAX_PAYLOAD = 0xFFFF };
#define DEFAULT_PORT "5550"

static int tcp_fd = -1;
static bool busy;   // last levels the card reported
static bool irq;

static bool read_all(uint8_t *buf, size_t n)
{
    while (n > 0) {
        ssize_t got = recv(tcp_fd, buf, n, 0);
        if (got <= 0) {
            fprintf(stderr, "tcp: connection closed by the emulator\n");
            return false;
        }
        buf += got;
        n -= (size_t)got;
    }
    return true;
}

static bool write_all(const uint8_t *buf, size_t n)
{
    while (n > 0) {
        ssize_t put = send(tcp_fd, buf, n, MSG_NOSIGNAL);
        if (put <= 0) {
            fprintf(stderr, "tcp: send failed: %s\n", strerror(errno));
            return false;
        }
        buf += put;
        n -= (size_t)put;
    }
    return true;
}

// Reads messages until the SPI reply; pin messages on the way update the
// levels.
static bool read_reply(uint8_t *rx, size_t n)
{
    for (;;) {
        uint8_t header[HEADER_SIZE];
        if (!read_all(header, sizeof header))
            return false;
        size_t len = header[1] | (size_t)header[2] << 8;
        uint8_t payload[MAX_PAYLOAD];
        if (!read_all(payload, len))
            return false;
        switch (header[0]) {
        case MSG_SPI:
            if (len != n) {
                fprintf(stderr, "tcp: sent %zu bytes, got %zu back\n", n, len);
                return false;
            }
            memcpy(rx, payload, n);
            return true;
        case MSG_IRQ:
            irq = len == 1 && payload[0] != 0;
            break;
        case MSG_BUSY:
            busy = len == 1 && payload[0] != 0;
            break;
        case MSG_VSYNC:
            break;
        default:
            fprintf(stderr, "tcp: unknown message type 0x%02X\n", header[0]);
            return false;
        }
    }
}

static bool tcp_transfer(const uint8_t *tx, uint8_t *rx, size_t n)
{
    while (n > 0) {
        size_t chunk = n < MAX_PAYLOAD ? n : MAX_PAYLOAD;
        uint8_t header[HEADER_SIZE] = { MSG_SPI, (uint8_t)chunk, (uint8_t)(chunk >> 8) };
        if (!write_all(header, sizeof header) || !write_all(tx, chunk) || !read_reply(rx, chunk))
            return false;
        tx += chunk;
        rx += chunk;
        n -= chunk;
    }
    return true;
}

static void tcp_close(void)
{
    close(tcp_fd);
    tcp_fd = -1;
}

bool link_tcp_open(const char *address, Link *link)
{
    char host[256];
    const char *port = DEFAULT_PORT;
    snprintf(host, sizeof host, "%s", address);
    char *colon = strrchr(host, ':');
    if (colon != nullptr) {
        *colon = '\0';
        port = colon + 1;
    }

    struct addrinfo hints = { .ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM };
    struct addrinfo *found;
    int err = getaddrinfo(host, port, &hints, &found);
    if (err != 0) {
        fprintf(stderr, "tcp: %s: %s\n", address, gai_strerror(err));
        return false;
    }
    for (struct addrinfo *a = found; a != nullptr && tcp_fd < 0; a = a->ai_next) {
        tcp_fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (tcp_fd >= 0 && connect(tcp_fd, a->ai_addr, a->ai_addrlen) != 0) {
            close(tcp_fd);
            tcp_fd = -1;
        }
    }
    freeaddrinfo(found);
    if (tcp_fd < 0) {
        fprintf(stderr, "tcp: cannot connect to %s:%s (is the emulator running?)\n", host, port);
        return false;
    }
    int on = 1;
    setsockopt(tcp_fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);

    *link = (Link){ .name = address, .transfer = tcp_transfer, .close = tcp_close };
    printf("tcp: connected to %s:%s\n", host, port);
    return true;
}
