// TCP link to the visual emulator, using its framed format (see
// src/comm/sdl/comm_sdl.h): SPI messages both ways, RESYNC to the card, and
// IRQ, BUSY and VSYNC from it. Transfers wait while the card is busy.
// POSIX sockets (Linux, Mac).

// getaddrinfo and friends are outside strict C23.
#define _DEFAULT_SOURCE

#include "link.h"

#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

// Same values as the emulator (comm_sdl.h); duplicated so the host tool
// doesn't depend on card sources.
enum { MSG_SPI = 0x00, MSG_RESYNC = 0x01 };                        // host -> card
enum { MSG_IRQ = 0x01, MSG_BUSY = 0x02, MSG_VSYNC = 0x03 };         // card -> host
enum { HEADER_SIZE = 3, MAX_PAYLOAD = 0xFFFF };
#define DEFAULT_PORT "5550"

static int tcp_fd = -1;
static bool busy;   // last levels the card reported
static bool irq;
static unsigned long vsyncs;   // VSYNC messages received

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

static uint8_t payload[MAX_PAYLOAD];

// Reads one message; pin and VSYNC messages update the state here. Returns
// the type (MSG_SPI: the bytes are in payload[0..*len)), or -1 on error.
static int read_message(size_t *len)
{
    uint8_t header[HEADER_SIZE];
    if (!read_all(header, sizeof header))
        return -1;
    *len = header[1] | (size_t)header[2] << 8;
    if (!read_all(payload, *len))
        return -1;
    switch (header[0]) {
    case MSG_SPI:
        break;
    case MSG_IRQ:
        irq = *len == 1 && payload[0] != 0;
        break;
    case MSG_BUSY:
        busy = *len == 1 && payload[0] != 0;
        break;
    case MSG_VSYNC:
        vsyncs++;
        break;
    default:
        fprintf(stderr, "tcp: unknown message type 0x%02X\n", header[0]);
        return -1;
    }
    return header[0];
}

// Reads messages until the SPI reply.
static bool read_reply(uint8_t *rx, size_t n)
{
    for (;;) {
        size_t len;
        int type = read_message(&len);
        if (type < 0)
            return false;
        if (type != MSG_SPI)
            continue;
        if (len != n) {
            fprintf(stderr, "tcp: sent %zu bytes, got %zu back\n", n, len);
            return false;
        }
        memcpy(rx, payload, n);
        return true;
    }
}

static bool readable_now(void)
{
    struct pollfd p = { .fd = tcp_fd, .events = POLLIN };
    return poll(&p, 1, 0) > 0;
}

// Takes the messages that already arrived, so the levels are current.
static bool catch_up(void)
{
    while (readable_now()) {
        size_t len;
        int type = read_message(&len);
        if (type < 0)
            return false;
        if (type == MSG_SPI) {
            fprintf(stderr, "tcp: SPI reply with no transfer\n");
            return false;
        }
    }
    return true;
}

// As a host on the busy pin: no bytes while the card says busy.
static bool wait_not_busy(void)
{
    if (!catch_up())
        return false;
    while (busy) {
        size_t len;
        if (read_message(&len) < 0)
            return false;
    }
    return true;
}

static bool tcp_transfer(const uint8_t *tx, uint8_t *rx, size_t n)
{
    while (n > 0) {
        size_t chunk = n < MAX_PAYLOAD ? n : MAX_PAYLOAD;
        uint8_t header[HEADER_SIZE] = { MSG_SPI, (uint8_t)chunk, (uint8_t)(chunk >> 8) };
        if (!wait_not_busy() || !write_all(header, sizeof header) || !write_all(tx, chunk)
            || !read_reply(rx, chunk))
            return false;
        tx += chunk;
        rx += chunk;
        n -= chunk;
    }
    return true;
}

static bool tcp_resync(void)
{
    uint8_t header[HEADER_SIZE] = { MSG_RESYNC, 0, 0 };
    return write_all(header, sizeof header);
}

// VSYNC messages already received are past: wait for a new one.
static bool tcp_wait_vsync(void)
{
    if (!catch_up())
        return false;
    unsigned long seen = vsyncs;
    while (vsyncs == seen) {
        size_t len;
        if (read_message(&len) < 0)
            return false;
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

    *link = (Link){ .name = address, .transfer = tcp_transfer, .resync = tcp_resync,
                    .wait_vsync = tcp_wait_vsync, .close = tcp_close };
    printf("tcp: connected to %s:%s\n", host, port);
    return true;
}
