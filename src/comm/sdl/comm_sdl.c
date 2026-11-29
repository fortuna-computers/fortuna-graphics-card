// SDL visual emulator transport: TCP socket, framed messages (see
// comm_sdl.h). Runs on the emulator's Core 0 thread; the event queue's lock
// is a mutex.
//
// Sockets are POSIX on Linux/Mac and Winsock on Windows; the block below
// hides the differences so the code after it is the same everywhere.

// POSIX sockets and MSG_NOSIGNAL are outside strict C23.
#define _DEFAULT_SOURCE

#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm/comm_lock.h"
#include "comm/commands.h"
#include "comm_sdl.h"
#include "comm/terminal_mode.h"
#include "demo/demo.h"
#include "output/output.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>

typedef SOCKET Socket;
#define NO_SOCKET INVALID_SOCKET
#define MSG_NOSIGNAL 0   // Windows has no SIGPIPE to suppress
#define poll WSAPoll

static void close_socket(Socket s)
{
    closesocket(s);
}

static const char *socket_error(void)
{
    static char text[32];
    snprintf(text, sizeof text, "Winsock error %d", WSAGetLastError());
    return text;
}

static bool sockets_start(void)
{
    WSADATA data;
    int err = WSAStartup(MAKEWORD(2, 2), &data);
    if (err != 0)
        fprintf(stderr, "comm: WSAStartup failed: Winsock error %d\n", err);
    return err == 0;
}

static void sockets_stop(void)
{
    WSACleanup();
}

static void set_receive_timeout(Socket s, int ms)
{
    DWORD timeout = (DWORD)ms;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);
}
#else
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

typedef int Socket;
#define NO_SOCKET (-1)

static void close_socket(Socket s)
{
    close(s);
}

static const char *socket_error(void)
{
    return strerror(errno);
}

static bool sockets_start(void)
{
    return true;
}

static void sockets_stop(void)
{
}

static void set_receive_timeout(Socket s, int ms)
{
    struct timeval timeout = { .tv_sec = ms / 1000, .tv_usec = ms % 1000 * 1000 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
}
#endif

enum {
    POLL_TIMEOUT_MS = 100,
    TERMINAL_POLL_MS = 10,
    // With a host connected, VSYNC messages go out within this time.
    VSYNC_POLL_MS = 1,
    // VSyncs missed while Core 0 was held up are sent at most this many at
    // once; the host only needs to know frames went by.
    MAX_VSYNC_BURST = 4,
    // A message that has started must finish within this time, or a stalled
    // host would block Core 0 (and quitting the emulator) forever.
    MESSAGE_TIMEOUT_MS = 2000,
    HEADER_SIZE = 3,
    MAX_PAYLOAD = 0xFFFF,
};

// Pico drawing time per pixel written. Fitted to the bench (2026-11-28): the
// skeleton animation (about 28k pixels, 240 bytes per frame) tops out at
// ~860 frames/s on the Pico; 35 ns gives 866 here, and 501 frames/s at 1 MHz
// (Pico 501.5). Rough: per-command costs are not modeled.
enum { CARD_NS_PER_PIXEL = 35 };

static const Uint64 SWAP_POLL_NS = 100 * SDL_NS_PER_US;
static const Uint64 SWAP_WAIT_LIMIT_NS = 100 * SDL_NS_PER_MS;   // several 60 Hz frames

static uint16_t port = COMM_TCP_DEFAULT_PORT;
static uint16_t uart_port = COMM_UART_DEFAULT_PORT;
static uint32_t uart_baud = COMM_UART_DEFAULT_BAUD;
static bool timing = true;
static uint32_t spi_hz = COMM_SDL_DEFAULT_SPI_HZ;

static Framebuffer *target;
// When the emulated Core 0 finishes the commands run so far (SDL ticks, ns).
// Drawing overlaps the next SPI message, as on the card; the host waits only
// when drawing falls behind (as if it obeyed the busy pin perfectly, so the
// emulator never drops bytes for being slow).
static Uint64 core0_free_ns;

static SDL_Mutex *mutex;
static bool sockets_started;
static Socket listen_socket = NO_SOCKET;
static Socket client_socket = NO_SOCKET;
static Socket uart_listen = NO_SOCKET;
static Socket uart_client = NO_SOCKET;
// With timing on, the next UART bytes are read only after the last ones
// would have crossed the serial line (SDL ticks, ns).
static Uint64 uart_free_ns;
static int sent_irq = -1;    // last level sent to the host; -1 = not yet
static int sent_busy = -1;
static uint32_t sent_vsyncs;   // output_vsync_count() as last reported

static uint8_t mosi[MAX_PAYLOAD];
static uint8_t miso[HEADER_SIZE + MAX_PAYLOAD];

void comm_sdl_configure(uint16_t new_port, bool new_timing, uint32_t new_spi_hz,
                        uint16_t new_uart_port, uint32_t new_uart_baud)
{
    port = new_port;
    uart_port = new_uart_port;
    uart_baud = new_uart_baud;
    timing = new_timing;
    spi_hz = new_spi_hz;
}

void comm_lock(void)
{
    SDL_LockMutex(mutex);
}

void comm_unlock(void)
{
    SDL_UnlockMutex(mutex);
}

static Socket listen_on(uint16_t tcp_port)
{
    Socket s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == NO_SOCKET) {
        fprintf(stderr, "comm: socket: %s\n", socket_error());
        return NO_SOCKET;
    }
    int on = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof on);
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(tcp_port),
        .sin_addr.s_addr = htonl(INADDR_ANY),   // the host may be another machine
    };
    if (bind(s, (struct sockaddr *)&addr, sizeof addr) != 0 || listen(s, 1) != 0) {
        fprintf(stderr, "comm: cannot listen on TCP port %u: %s\n", tcp_port, socket_error());
        close_socket(s);
        return NO_SOCKET;
    }
    return s;
}

bool comm_init(Framebuffer *fb)
{
    mutex = SDL_CreateMutex();   // first: comm_core_init empties the event queue under it
    if (mutex == nullptr) {
        fprintf(stderr, "comm: cannot create mutex: %s\n", SDL_GetError());
        return false;
    }
    if (!comm_core_init(fb))
        return false;
    target = fb;

    sockets_started = sockets_start();
    if (!sockets_started)
        return false;
    listen_socket = listen_on(port);
    if (listen_socket == NO_SOCKET)
        return false;
    uart_listen = listen_on(uart_port);
    if (uart_listen == NO_SOCKET)
        return false;
    printf("comm: UART on TCP port %u (%s)\n", uart_port,
           timing ? "paced like a serial line" : "no timing");
    if (timing)
        printf("comm: listening on TCP port %u (Pico timing: SPI %lu Hz, %d ns per pixel)\n", port,
               (unsigned long)spi_hz, CARD_NS_PER_PIXEL);
    else
        printf("comm: listening on TCP port %u (no timing: PC speed)\n", port);
    return true;
}

static void disconnect(const char *why)
{
    printf("comm: SPI host disconnected (%s)\n", why);
    close_socket(client_socket);
    client_socket = NO_SOCKET;
}

static bool read_all(uint8_t *buf, size_t n)
{
    while (n > 0) {
        long got = recv(client_socket, (char *)buf, (int)n, 0);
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
        long put = send(client_socket, (const char *)buf, (int)n, MSG_NOSIGNAL);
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

static bool send_vsyncs(void)
{
    uint32_t now = output_vsync_count();
    uint32_t n = now - sent_vsyncs;
    if (n > MAX_VSYNC_BURST)
        n = MAX_VSYNC_BURST;
    sent_vsyncs = now;
    for (uint32_t i = 0; i < n; i++)
        if (!send_message(COMM_TCP_VSYNC, nullptr, 0))
            return false;
    return true;
}

// Pins and VSyncs, after anything that may have changed them.
static bool send_signals(void)
{
    return send_pin_changes() && send_vsyncs();
}

// Waits until s is readable, or until the UART has something to do (its
// bytes are taken by service_uart), or the timeout.
static bool wait_readable(Socket s, int timeout_ms)
{
    struct pollfd p[2] = { { .fd = s, .events = POLLIN } };
    Socket uart = uart_client != NO_SOCKET ? uart_client : uart_listen;
    int n = 1;
    if (uart != NO_SOCKET && SDL_GetTicksNS() >= uart_free_ns)
        p[n++] = (struct pollfd){ .fd = uart, .events = POLLIN };
    return poll(p, n, timeout_ms) > 0 && (p[0].revents & POLLIN);
}

static void uart_disconnect(const char *why)
{
    printf("comm: UART disconnected (%s)\n", why);
    close_socket(uart_client);
    uart_client = NO_SOCKET;
}

void comm_uart_write(const uint8_t *data, size_t n)
{
    while (uart_client != NO_SOCKET && n > 0) {
        long put = send(uart_client, (const char *)data, (int)n, MSG_NOSIGNAL);
        if (put <= 0) {
            uart_disconnect("write failed");
            return;
        }
        data += put;
        n -= (size_t)put;
    }
}

bool comm_uart_set_baud(uint32_t baud)
{
    if (baud == 0) {
        fprintf(stderr, "comm: UART speed 0 refused\n");
        return false;
    }
    uart_baud = baud;
    printf("comm: UART paced at %lu baud\n", (unsigned long)baud);
    return true;
}

static bool readable_now(Socket s)
{
    struct pollfd p = { .fd = s, .events = POLLIN };
    return poll(&p, 1, 0) > 0;
}

// One remote computer at a time; a second one waits in the backlog.
static void service_uart(void)
{
    if (uart_client == NO_SOCKET) {
        if (uart_listen == NO_SOCKET || !readable_now(uart_listen))
            return;
        uart_client = accept(uart_listen, nullptr, nullptr);
        if (uart_client == NO_SOCKET) {
            fprintf(stderr, "comm: UART accept: %s\n", socket_error());
            return;
        }
        int on = 1;
        setsockopt(uart_client, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, sizeof on);
        printf("comm: UART connected\n");
    }
    if (SDL_GetTicksNS() < uart_free_ns || !readable_now(uart_client))
        return;
    uint8_t buf[256];
    long got = recv(uart_client, (char *)buf, sizeof buf, 0);
    if (got <= 0) {
        uart_disconnect("connection closed");
        return;
    }
    comm_uart_received(buf, (size_t)got);
    if (timing)   // 10 bits per byte (8N1)
        uart_free_ns = SDL_GetTicksNS() + (Uint64)got * 10 * 1000000000u / uart_baud;
}

// Core 0 must come back quickly while it has drawing to do: commands held
// for a swap, or the demo's next frame; and often in terminal mode, for the
// keyboard, the cursor's blinking and paced UART bytes.
static int poll_timeout_ms(void)
{
    if (fb_swap_pending(target) || demo_running() || commands_defragment_waiting()
        || uart_free_ns > SDL_GetTicksNS())
        return 1;
    if (client_socket != NO_SOCKET)
        return VSYNC_POLL_MS;
    return terminal_mode_active() ? TERMINAL_POLL_MS : POLL_TIMEOUT_MS;
}

static void accept_host(void)
{
    if (!wait_readable(listen_socket, poll_timeout_ms()))
        return;
    struct sockaddr_in from;
    socklen_t from_len = sizeof from;
    client_socket = accept(listen_socket, (struct sockaddr *)&from, &from_len);
    if (client_socket == NO_SOCKET) {
        fprintf(stderr, "comm: accept: %s\n", socket_error());
        return;
    }
    int on = 1;
    setsockopt(client_socket, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, sizeof on);
    set_receive_timeout(client_socket, MESSAGE_TIMEOUT_MS);
    char address[INET_ADDRSTRLEN] = "?";
    inet_ntop(AF_INET, &from.sin_addr, address, sizeof address);
    printf("comm: host connected from %s\n", address);
    sent_irq = -1;
    sent_busy = -1;
    sent_vsyncs = output_vsync_count();
    if (!send_pin_changes())
        disconnect("write failed");
}

static void wait_until(Uint64 deadline_ns)
{
    Uint64 now = SDL_GetTicksNS();
    if (now < deadline_ns)
        SDL_DelayPrecise(deadline_ns - now);
}

// Runs the waiting commands and books the time the Pico would spend drawing
// them on the emulated Core 0.
static void run_commands(void)
{
    uint64_t before = target->pixels_drawn;
    comm_core_run();
    Uint64 cost = (target->pixels_drawn - before) * CARD_NS_PER_PIXEL;
    Uint64 now = SDL_GetTicksNS();
    core0_free_ns = (core0_free_ns > now ? core0_free_ns : now) + cost;
}

// Commands are held after a swap request until the output's next VSync. If
// the queue fills meanwhile, wait for it rather than drop bytes, as a host
// obeying the busy pin would; but not forever, in case the output stopped.
static void run_commands_while_busy(void)
{
    run_commands();
    Uint64 give_up = SDL_GetTicksNS() + SWAP_WAIT_LIMIT_NS;
    while (comm_busy() && fb_swap_pending(target) && SDL_GetTicksNS() < give_up) {
        SDL_DelayNS(SWAP_POLL_NS);
        run_commands();
    }
}

static void serve_host(void)
{
    // Held commands run within a millisecond of the VSync that frees them.
    if (!wait_readable(client_socket, poll_timeout_ms())) {
        run_commands();   // commands held for a swap, if no more bytes came
        if (!send_signals())
            disconnect("write failed");
        return;
    }

    uint8_t header[HEADER_SIZE];
    if (!read_all(header, sizeof header)) {
        disconnect("connection closed or timed out");
        return;
    }
    size_t len = header[1] | (size_t)header[2] << 8;
    if (!read_all(mosi, len)) {
        disconnect("connection closed or timed out mid-message");
        return;
    }
    if (header[0] == COMM_TCP_RESYNC) {
        comm_resync();
        run_commands();
        if (!send_signals())
            disconnect("write failed");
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
            run_commands_while_busy();
    }
    // The message takes its SPI time, and longer if Core 0 is still drawing
    // earlier commands.
    if (timing) {
        Uint64 spi_end = start + (Uint64)len * 8 * 1000000000u / spi_hz;
        wait_until(spi_end > core0_free_ns ? spi_end : core0_free_ns);
    }
    // Busy may have risen while the bytes came in; report it before the reply.
    if (!send_signals() || !send_message(COMM_TCP_SPI, miso, len)) {
        disconnect("write failed");
        return;
    }
    run_commands();
    if (!send_signals())
        disconnect("write failed");
}

void comm_poll(void)
{
    if (listen_socket == NO_SOCKET)
        return;
    service_uart();
    if (client_socket == NO_SOCKET)
        accept_host();
    else
        serve_host();
    if (client_socket == NO_SOCKET)
        run_commands();   // commands keep running with no host connected
    // The demo draws as fast as the Pico would.
    if (timing && demo_running())
        wait_until(core0_free_ns);
}

void comm_stop(void)
{
    if (client_socket != NO_SOCKET)
        close_socket(client_socket);
    if (listen_socket != NO_SOCKET)
        close_socket(listen_socket);
    client_socket = listen_socket = NO_SOCKET;
    if (uart_client != NO_SOCKET)
        close_socket(uart_client);
    if (uart_listen != NO_SOCKET)
        close_socket(uart_listen);
    uart_client = uart_listen = NO_SOCKET;
    if (sockets_started)
        sockets_stop();
    sockets_started = false;
    SDL_DestroyMutex(mutex);
    mutex = nullptr;
}
