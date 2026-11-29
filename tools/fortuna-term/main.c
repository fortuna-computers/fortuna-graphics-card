// fortuna-term: the terminal sharing tool (task 12.4). Puts a shell (or any
// command) on a pseudo-terminal and connects it to the card's UART: a serial
// port (FTDI cable, the Pi's UART) or the SDL emulator's UART port over TCP.
//
// A serial line can't tell the shell the card's size the way xterm's pty
// does, so the card sends size reports (ESC [ 8 ; rows ; cols t) in the
// byte stream. This tool asks for one at start (ESC [ 18 t), takes every
// report out of the stream and sets the pty's size, so the kernel sends
// SIGWINCH to the running program, as in xterm.
//
//   fortuna-term [--serial DEVICE | --tcp HOST:PORT] [--baud N] [-- COMMAND ARGS...]
//
// With neither link given it talks to the real card: --serial /dev/serial0
// (the bench Pi's UART) at 115200 baud.
// The command defaults to $SHELL (or /bin/sh), started with
// TERM=xterm-16color. The tool ends when the command does, or when the link
// closes. POSIX only.
#define _DEFAULT_SOURCE   // forkpty, cfmakeraw, getaddrinfo

#include "size_filter.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

enum {
    SIZE_WAIT_MS = 2000,   // how long to wait for the card's first size report
    QUIET_MS = 50,         // a partial report held this long is just bytes
    DEFAULT_ROWS = 24,
    DEFAULT_COLS = 80,
};

static const char SIZE_QUERY[] = "\033[18t";
static const char DEFAULT_SERIAL_DEVICE[] = "/dev/serial0";   // the bench Pi's UART

typedef struct {
    const char *tcp;      // HOST:PORT
    const char *serial;   // device
    unsigned baud;
    char **command;       // null = the shell
} Options;

static void usage(void)
{
    fprintf(stderr, "usage: fortuna-term [--serial DEVICE | --tcp HOST:PORT] [--baud N] "
                    "[-- COMMAND ARGS...]\n"
                    "       default: --serial %s --baud 115200 (the real card); "
                    "the emulator is --tcp localhost:5551\n", DEFAULT_SERIAL_DEVICE);
}

static bool parse_args(int argc, char **argv, Options *opt)
{
    *opt = (Options){ .baud = 115200 };
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--tcp") == 0 && i + 1 < argc) {
            opt->tcp = argv[++i];
        } else if (strcmp(argv[i], "--serial") == 0 && i + 1 < argc) {
            opt->serial = argv[++i];
        } else if (strcmp(argv[i], "--baud") == 0 && i + 1 < argc) {
            char *end;
            unsigned long n = strtoul(argv[++i], &end, 10);
            if (*end != '\0' || n == 0) {
                fprintf(stderr, "fortuna-term: bad baud rate '%s'\n", argv[i]);
                return false;
            }
            opt->baud = (unsigned)n;
        } else if (strcmp(argv[i], "--") == 0 && i + 1 < argc) {
            opt->command = &argv[i + 1];
            break;
        } else {
            usage();
            return false;
        }
    }
    if (opt->tcp != nullptr && opt->serial != nullptr) {
        usage();
        return false;
    }
    if (opt->tcp == nullptr && opt->serial == nullptr)
        opt->serial = DEFAULT_SERIAL_DEVICE;   // the real card on the bench Pi
    return true;
}

// ---- the link to the card -----------------------------------------------

static int open_tcp(const char *spec)
{
    char host[256];
    const char *colon = strrchr(spec, ':');
    if (colon == nullptr || (size_t)(colon - spec) >= sizeof host) {
        fprintf(stderr, "fortuna-term: '%s' is not HOST:PORT\n", spec);
        return -1;
    }
    memcpy(host, spec, (size_t)(colon - spec));
    host[colon - spec] = '\0';

    struct addrinfo hints = { .ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM };
    struct addrinfo *addrs;
    int err = getaddrinfo(host, colon + 1, &hints, &addrs);
    if (err != 0) {
        fprintf(stderr, "fortuna-term: %s: %s\n", spec, gai_strerror(err));
        return -1;
    }
    int fd = -1;
    for (struct addrinfo *a = addrs; a != nullptr && fd < 0; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd >= 0 && connect(fd, a->ai_addr, a->ai_addrlen) != 0) {
            close(fd);
            fd = -1;
        }
    }
    freeaddrinfo(addrs);
    if (fd < 0) {
        fprintf(stderr, "fortuna-term: cannot connect to %s: %s\n", spec, strerror(errno));
        return -1;
    }
    int on = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
    return fd;
}

static speed_t baud_constant(unsigned baud)
{
    static const struct {
        unsigned baud;
        speed_t speed;
    } speeds[] = {
        { 9600, B9600 }, { 19200, B19200 }, { 38400, B38400 }, { 57600, B57600 },
        { 115200, B115200 }, { 230400, B230400 },
#ifdef B460800
        { 460800, B460800 },
#endif
#ifdef B921600
        { 921600, B921600 },
#endif
    };
    for (size_t i = 0; i < sizeof speeds / sizeof speeds[0]; i++)
        if (speeds[i].baud == baud)
            return speeds[i].speed;
    return 0;
}

static int open_serial(const char *device, unsigned baud)
{
    speed_t speed = baud_constant(baud);
    if (speed == 0) {
        fprintf(stderr, "fortuna-term: unsupported baud rate %u\n", baud);
        return -1;
    }
    int fd = open(device, O_RDWR | O_NOCTTY);
    if (fd < 0) {
        fprintf(stderr, "fortuna-term: cannot open %s: %s\n", device, strerror(errno));
        return -1;
    }
    struct termios t;
    if (tcgetattr(fd, &t) != 0) {
        fprintf(stderr, "fortuna-term: %s is not a serial port: %s\n", device, strerror(errno));
        close(fd);
        return -1;
    }
    cfmakeraw(&t);   // 8 bits, no parity, no translation
    t.c_cflag &= ~(tcflag_t)(CSTOPB | CRTSCTS);
    t.c_cflag |= CLOCAL | CREAD;
    cfsetispeed(&t, speed);
    cfsetospeed(&t, speed);
    if (tcsetattr(fd, TCSANOW, &t) != 0) {
        fprintf(stderr, "fortuna-term: cannot set up %s: %s\n", device, strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

static bool write_all(int fd, const uint8_t *data, size_t n)
{
    while (n > 0) {
        ssize_t put = write(fd, data, n);
        if (put < 0 && errno == EINTR)
            continue;
        if (put <= 0)
            return false;
        data += put;
        n -= (size_t)put;
    }
    return true;
}

// ---- size -----------------------------------------------------------------

// Asks the card for its size and waits for the answer; anything else that
// arrives before it is dropped (nothing is running yet to read it).
static void query_size(int link, SizeFilter *filter)
{
    if (!write_all(link, (const uint8_t *)SIZE_QUERY, sizeof SIZE_QUERY - 1))
        return;
    int waited = 0;
    while (!filter->changed && waited < SIZE_WAIT_MS) {
        struct pollfd p = { .fd = link, .events = POLLIN };
        if (poll(&p, 1, 100) <= 0) {
            waited += 100;
            continue;
        }
        uint8_t in[256], out[256 + SIZE_FILTER_HELD_MAX];
        ssize_t got = read(link, in, sizeof in);
        if (got <= 0)
            return;
        size_filter_feed(filter, in, (size_t)got, out);
    }
}

static void apply_size(int pty, SizeFilter *filter)
{
    if (!filter->changed)
        return;
    filter->changed = false;
    struct winsize ws = { .ws_row = (unsigned short)filter->rows,
                          .ws_col = (unsigned short)filter->cols };
    if (ioctl(pty, TIOCSWINSZ, &ws) != 0)
        fprintf(stderr, "fortuna-term: cannot resize the pty: %s\n", strerror(errno));
    else
        fprintf(stderr, "fortuna-term: card size %dx%d\n", filter->cols, filter->rows);
}

// ---- the command on the pty --------------------------------------------------

static pid_t start_command(char **command, int *pty, int rows, int cols)
{
    struct winsize ws = { .ws_row = (unsigned short)rows, .ws_col = (unsigned short)cols };
    pid_t pid = forkpty(pty, nullptr, nullptr, &ws);
    if (pid < 0) {
        fprintf(stderr, "fortuna-term: forkpty: %s\n", strerror(errno));
        return -1;
    }
    if (pid == 0) {
        setenv("TERM", "xterm-16color", 1);
        if (command != nullptr) {
            execvp(command[0], command);
            fprintf(stderr, "fortuna-term: cannot run %s: %s\n", command[0], strerror(errno));
        } else {
            const char *shell = getenv("SHELL");
            if (shell == nullptr || *shell == '\0')
                shell = "/bin/sh";
            execl(shell, shell, (char *)nullptr);
            fprintf(stderr, "fortuna-term: cannot run %s: %s\n", shell, strerror(errno));
        }
        _exit(127);
    }
    return pid;
}

// Card -> pty (size reports taken out) and pty -> card, until either side
// closes.
static void relay(int link, int pty, SizeFilter *filter)
{
    uint8_t in[4096], out[sizeof in + SIZE_FILTER_HELD_MAX];
    for (;;) {
        struct pollfd p[2] = { { .fd = link, .events = POLLIN }, { .fd = pty, .events = POLLIN } };
        int ready = poll(p, 2, filter->held_len > 0 ? QUIET_MS : -1);
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready < 0) {
            fprintf(stderr, "fortuna-term: poll: %s\n", strerror(errno));
            return;
        }
        if (ready == 0) {   // quiet: a partial report was just bytes
            size_t n = size_filter_flush(filter, out);
            if (!write_all(pty, out, n))
                return;
            continue;
        }
        if (p[0].revents & (POLLIN | POLLHUP | POLLERR)) {
            ssize_t got = read(link, in, sizeof in);
            if (got <= 0) {
                fprintf(stderr, "fortuna-term: the card closed the link\n");
                return;
            }
            size_t n = size_filter_feed(filter, in, (size_t)got, out);
            apply_size(pty, filter);
            if (!write_all(pty, out, n))
                return;
        }
        if (p[1].revents & (POLLIN | POLLHUP | POLLERR)) {
            ssize_t got = read(pty, in, sizeof in);
            if (got <= 0)
                return;   // the command ended (EIO on Linux)
            if (!write_all(link, in, (size_t)got)) {
                fprintf(stderr, "fortuna-term: cannot write to the card: %s\n", strerror(errno));
                return;
            }
        }
    }
}

int main(int argc, char **argv)
{
    Options opt;
    if (!parse_args(argc, argv, &opt))
        return EXIT_FAILURE;
    signal(SIGPIPE, SIG_IGN);   // a closed socket shows up as a failed write

    int link = opt.tcp != nullptr ? open_tcp(opt.tcp) : open_serial(opt.serial, opt.baud);
    if (link < 0)
        return EXIT_FAILURE;

    SizeFilter filter = {};
    query_size(link, &filter);
    int rows = DEFAULT_ROWS, cols = DEFAULT_COLS;
    if (filter.changed) {
        rows = filter.rows;
        cols = filter.cols;
        filter.changed = false;
        fprintf(stderr, "fortuna-term: card size %dx%d\n", cols, rows);
    } else {
        fprintf(stderr, "fortuna-term: no size report from the card (is it in terminal mode?); "
                        "using %dx%d\n", cols, rows);
    }

    int pty;
    pid_t pid = start_command(opt.command, &pty, rows, cols);
    if (pid < 0) {
        close(link);
        return EXIT_FAILURE;
    }
    relay(link, pty, &filter);

    close(pty);
    close(link);
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : EXIT_FAILURE;
}
