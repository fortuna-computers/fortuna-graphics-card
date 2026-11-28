// SDL visual emulator transport: TCP socket (POSIX), framed messages (see
// comm_sdl.h). Runs on the emulator's Core 0 thread; the lock is a mutex
// because the input module will push events from the main thread.

// POSIX sockets and MSG_NOSIGNAL are outside strict C23.
#define _DEFAULT_SOURCE

#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm/comm_lock.h"
#include "comm_sdl.h"
#include "sysinfo/sysinfo.h"

#include <SDL3/SDL.h>

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

enum { POLL_TIMEOUT_MS = 100, HEADER_SIZE = 3, MAX_PAYLOAD = 0xFFFF };

static uint16_t port = COMM_TCP_DEFAULT_PORT;
static bool rate_limit = true;

static SDL_Mutex *mutex;
static int listen_fd = -1;
static int client_fd = -1;
static int sent_irq = -1;    // last level sent to the host; -1 = not yet
static int sent_busy = -1;

static uint8_t mosi[MAX_PAYLOAD];
static uint8_t miso[HEADER_SIZE + MAX_PAYLOAD];

void comm_sdl_configure(uint16_t new_port, bool new_rate_limit)
{
    port = new_port;
    rate_limit = new_rate_limit;
}

void comm_lock(void)
{
    SDL_LockMutex(mutex);
}

void comm_unlock(void)
{
    SDL_UnlockMutex(mutex);
}

bool comm_init(void)
{
    mutex = SDL_CreateMutex();
    if (mutex == nullptr) {
        fprintf(stderr, "comm: cannot create mutex: %s\n", SDL_GetError());
        return false;
    }
    comm_core_reset();

    listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        fprintf(stderr, "comm: socket: %s\n", strerror(errno));
        return false;
    }
    int on = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(port),
        .sin_addr.s_addr = htonl(INADDR_ANY),   // the host may be another machine
    };
    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof addr) < 0 || listen(listen_fd, 1) < 0) {
        fprintf(stderr, "comm: cannot listen on TCP port %u: %s\n", port, strerror(errno));
        close(listen_fd);
        listen_fd = -1;
        return false;
    }
    printf("comm: listening on TCP port %u (SPI rate limit %s)\n", port, rate_limit ? "on" : "off");
    return true;
}

static void disconnect(const char *why)
{
    printf("comm: host disconnected (%s)\n", why);
    close(client_fd);
    client_fd = -1;
}

static bool read_all(uint8_t *buf, size_t n)
{
    while (n > 0) {
        ssize_t got = recv(client_fd, buf, n, 0);
        if (got <= 0)
            return false;
        buf += got;
        n -= (size_t)got;
    }
    return true;
}

static bool write_all(const uint8_t *buf, size_t n)
{
    while (n > 0) {
        ssize_t put = send(client_fd, buf, n, MSG_NOSIGNAL);
        if (put <= 0)
            return false;
        buf += put;
        n -= (size_t)put;
    }
    return true;
}

static bool send_message(uint8_t type, const uint8_t *payload, size_t len)
{
    uint8_t header[HEADER_SIZE] = { type, (uint8_t)len, (uint8_t)(len >> 8) };
    return write_all(header, sizeof header) && write_all(payload, len);
}

static bool send_pin_changes(void)
{
    uint8_t irq = comm_irq();
    uint8_t busy = comm_busy();
    if (irq != sent_irq) {
        if (!send_message(COMM_TCP_IRQ, &irq, 1))
            return false;
        sent_irq = irq;
    }
    if (busy != sent_busy) {
        if (!send_message(COMM_TCP_BUSY, &busy, 1))
            return false;
        sent_busy = busy;
    }
    return true;
}

static void accept_host(void)
{
    struct pollfd p = { .fd = listen_fd, .events = POLLIN };
    if (poll(&p, 1, POLL_TIMEOUT_MS) <= 0)
        return;
    struct sockaddr_in from;
    socklen_t from_len = sizeof from;
    client_fd = accept(listen_fd, (struct sockaddr *)&from, &from_len);
    if (client_fd < 0) {
        fprintf(stderr, "comm: accept: %s\n", strerror(errno));
        return;
    }
    int on = 1;
    setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
    printf("comm: host connected from %s\n", inet_ntoa(from.sin_addr));
    sent_irq = -1;
    sent_busy = -1;
    if (!send_pin_changes())
        disconnect("write failed");
}

// Sleeps until n bytes would have taken at the card's SPI clock.
static void wait_spi_time(Uint64 start_ns, size_t n)
{
    SysInfo info;
    sysinfo_get(&info);
    Uint64 spi_ns = (Uint64)n * 8 * 1000 / info.max_spi_clock_mhz;
    Uint64 elapsed = SDL_GetTicksNS() - start_ns;
    if (elapsed < spi_ns)
        SDL_DelayPrecise(spi_ns - elapsed);
}

static void serve_host(void)
{
    struct pollfd p = { .fd = client_fd, .events = POLLIN };
    if (poll(&p, 1, POLL_TIMEOUT_MS) <= 0)
        return;

    uint8_t header[HEADER_SIZE];
    if (!read_all(header, sizeof header)) {
        disconnect("connection closed");
        return;
    }
    size_t len = header[1] | (size_t)header[2] << 8;
    if (!read_all(mosi, len)) {
        disconnect("connection closed mid-message");
        return;
    }
    if (header[0] != COMM_TCP_SPI) {
        fprintf(stderr, "comm: unknown TCP message type 0x%02X\n", header[0]);
        disconnect("protocol error");
        return;
    }

    Uint64 start = SDL_GetTicksNS();
    for (size_t i = 0; i < len; i++) {
        miso[i] = comm_spi_exchange(mosi[i]);
        // On the card, Core 0 runs commands while bytes keep arriving.
        if (comm_busy())
            comm_core_run();
    }
    if (rate_limit)
        wait_spi_time(start, len);
    // Busy may have risen while the bytes came in; report it before the reply.
    if (!send_pin_changes() || !send_message(COMM_TCP_SPI, miso, len)) {
        disconnect("write failed");
        return;
    }
    comm_core_run();
    if (!send_pin_changes())
        disconnect("write failed");
}

void comm_poll(void)
{
    if (listen_fd < 0)
        return;
    if (client_fd < 0)
        accept_host();
    else
        serve_host();
    if (client_fd < 0)
        comm_core_run();   // commands keep running with no host connected
}

void comm_stop(void)
{
    if (client_fd >= 0)
        close(client_fd);
    if (listen_fd >= 0)
        close(listen_fd);
    client_fd = listen_fd = -1;
    SDL_DestroyMutex(mutex);
    mutex = nullptr;
}
