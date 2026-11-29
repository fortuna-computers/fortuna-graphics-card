// tmux and Neovim compatibility (task 9.11, doc/modules/terminal.md): the
// real programs run in a pseudo-terminal on the PC, wired to the test
// emulator's UART the way fortuna-term wires a shell to a card. Keys are
// typed on the card's keyboard and clicks made with its mouse; the pty's
// output reaches the card in small random chunks (fixed seed), so escape
// sequences split anywhere. Each step waits until the program goes quiet,
// then compares the screen with a reference image and checks that no escape
// sequence leaked into the text.
//
// Version drift: the references hold what tmux 3.5a and Neovim 0.12 draw;
// tmux.conf pins what tmux 3.8 changed (PS1, current window style). Another
// version may draw differently (look at the .fail.png and run
// `make update-refs`). Skipped (exit 77) when tmux or nvim isn't installed.
#define _GNU_SOURCE   // forkpty, clearenv, mkdtemp under -std=c2x

#include "check.h"
#include "reference.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "fonts/fonts.h"
#include "input/input.h"
#include "input/input_core.h"
#include "output/output.h"
#include "size_filter.h"
#include "terminal/terminal.h"

#include <vterm.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum {
    QUIET_MS = 400,       // a program is done drawing after this long without output
    MAX_WAIT_MS = 15000,  // give up waiting (the check after it fails)
    CHUNK_MAX = 24,       // pty output reaches the card in chunks of 1..CHUNK_MAX bytes
    SKIP = 77,            // CTest's SKIP_RETURN_CODE
};

enum {
    KEY_ENTER = 0x28,
    KEY_ESCAPE = 0x29,
    KEY_F12 = 0x45,
    KEY_LCTRL = 0xE0,
    KEY_LSHIFT = 0xE1,
    BUTTON_LEFT = 1,
};

static Framebuffer card;
static char tools_dir[256];   // scratch directory: HOME, tmux socket, files
static char tmux_path[256], nvim_path[256];

// ---- the remote side: a program on a pty -----------------------------------

typedef struct {
    pid_t pid;
    int fd;               // pty master
    SizeFilter filter;    // takes the card's size reports out, as fortuna-term does
    VTerm *shadow;        // an independent libvterm fed the same bytes: its text is checked
    uint32_t rng;
} Remote;

static Remote remote;

static long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static uint32_t next_random(void)
{
    remote.rng = remote.rng * 1103515245u + 12345u;
    return remote.rng >> 16;
}

static bool find_program(const char *name, char *out, size_t size)
{
    const char *path = getenv("PATH");
    char dirs[4096];
    snprintf(dirs, sizeof dirs, "%s", path != nullptr ? path : "/usr/bin:/bin");
    for (char *dir = strtok(dirs, ":"); dir != nullptr; dir = strtok(nullptr, ":")) {
        snprintf(out, size, "%s/%s", dir, name);
        if (access(out, X_OK) == 0)
            return true;
    }
    return false;
}

static void set_pty_size(int rows, int cols)
{
    struct winsize ws = { .ws_row = (unsigned short)rows, .ws_col = (unsigned short)cols };
    if (ioctl(remote.fd, TIOCSWINSZ, &ws) != 0)
        fprintf(stderr, "compat: TIOCSWINSZ %dx%d: %s\n", cols, rows, strerror(errno));
    vterm_set_size(remote.shadow, rows, cols);
}

// A fixed environment, so prompts and colors don't depend on the user's.
static void child_environment(void)
{
    char path[1024];
    snprintf(path, sizeof path, "%s", getenv("PATH") != nullptr ? getenv("PATH") : "/usr/bin:/bin");
    clearenv();
    setenv("PATH", path, 1);
    setenv("TERM", "xterm-16color", 1);
    setenv("HOME", tools_dir, 1);
    setenv("XDG_CONFIG_HOME", tools_dir, 1);
    setenv("XDG_DATA_HOME", tools_dir, 1);
    setenv("XDG_STATE_HOME", tools_dir, 1);
    setenv("XDG_CACHE_HOME", tools_dir, 1);
    setenv("TMUX_TMPDIR", tools_dir, 1);
    setenv("SHELL", "/bin/sh", 1);
    setenv("PS1", "$ ", 1);
    setenv("LANG", "C.UTF-8", 1);
}

static void remote_start(char *const argv[], int rows, int cols)
{
    struct winsize ws = { .ws_row = (unsigned short)rows, .ws_col = (unsigned short)cols };
    pid_t pid = forkpty(&remote.fd, nullptr, nullptr, &ws);
    if (pid < 0) {
        fprintf(stderr, "compat: forkpty: %s\n", strerror(errno));
        exit(1);
    }
    if (pid == 0) {
        child_environment();
        if (chdir(tools_dir) != 0)
            _exit(126);
        execv(argv[0], argv);
        _exit(127);
    }
    remote.pid = pid;
    remote.filter = (SizeFilter){};
    remote.rng = 1;
    fcntl(remote.fd, F_SETFL, O_NONBLOCK);
    remote.shadow = vterm_new(rows, cols);
    vterm_set_utf8(remote.shadow, 1);
    vterm_screen_reset(vterm_obtain_screen(remote.shadow), 1);
}

static void remote_stop(void)
{
    kill(remote.pid, SIGHUP);
    waitpid(remote.pid, nullptr, 0);
    close(remote.fd);
    vterm_free(remote.shadow);
}

// The card's UART output (keys, answers to queries) to the program; a size
// report resizes the pty instead.
static void card_to_remote(void)
{
    uint8_t in[512], out[512 + SIZE_FILTER_HELD_MAX];
    size_t n;
    while ((n = comm_test_uart_take(in, sizeof in)) > 0) {
        size_t m = size_filter_feed(&remote.filter, in, n, out);
        m += size_filter_flush(&remote.filter, out + m);   // nothing more is coming now
        if (getenv("COMPAT_DEBUG") != nullptr) {
            fprintf(stderr, "card->pty:");
            for (size_t i = 0; i < m; i++)
                fprintf(stderr, out[i] < 32 || out[i] > 126 ? " %02x" : " %c", out[i]);
            fprintf(stderr, "\n");
        }
        if (m > 0 && write(remote.fd, out, m) != (ssize_t)m)
            fprintf(stderr, "compat: write to pty: %s\n", strerror(errno));
    }
    if (remote.filter.changed) {
        remote.filter.changed = false;
        set_pty_size(remote.filter.rows, remote.filter.cols);
    }
}

// The program's output to the card (and the shadow), in random chunks.
static bool remote_to_card(void)
{
    uint8_t buf[4096];
    ssize_t got = read(remote.fd, buf, sizeof buf);
    if (got <= 0)
        return false;
    vterm_input_write(remote.shadow, (const char *)buf, (size_t)got);
    if (getenv("COMPAT_DEBUG") != nullptr) {
        fprintf(stderr, "pty->card:");
        for (ssize_t i = 0; i < got && i < 200; i++)
            fprintf(stderr, buf[i] < 32 || buf[i] > 126 ? " %02x" : "%c", buf[i]);
        fprintf(stderr, "\n");
    }
    for (ssize_t i = 0; i < got;) {
        size_t chunk = 1 + next_random() % CHUNK_MAX;
        if (chunk > (size_t)(got - i))
            chunk = (size_t)(got - i);
        comm_test_uart_send(buf + i, chunk);
        card_to_remote();   // answers go back between chunks, as on a real line
        i += (ssize_t)chunk;
    }
    return true;
}

// Moves bytes both ways until the program has been quiet for QUIET_MS.
// VSyncs don't advance (output_frame is never called), so the cursor's
// blink phase stays where it was and the pictures are repeatable; the cursor
// itself waits for show_cursor.
static void settle(void)
{
    long start = now_ms(), last = start;
    while (now_ms() - last < QUIET_MS && now_ms() - start < MAX_WAIT_MS) {
        comm_test_uart_send(nullptr, 0);   // the card handles input events
        card_to_remote();
        struct pollfd p = { .fd = remote.fd, .events = POLLIN };
        if (poll(&p, 1, 10) > 0 && remote_to_card())
            last = now_ms();
    }
    card_to_remote();
}

// ---- the user: keyboard and mouse -----------------------------------------

// US layout: the key and whether Shift is needed, for printable ASCII.
static bool ascii_key(char c, uint8_t *hid, bool *shift)
{
    // From HID 0x1E ('1') to 0x38 ('/'); 0x32 is a non-US key, never typed.
    static const char plain[] = "1234567890\n\x1b\b\t -=[]\\\x01;'`,./";
    static const char shifted[] = "!@#$%^&*()\n\x1b\b\t _+{}|\x01:\"~<>?";
    *shift = false;
    if (c >= 'a' && c <= 'z') {
        *hid = (uint8_t)(0x04 + c - 'a');
        return true;
    }
    if (c >= 'A' && c <= 'Z') {
        *hid = (uint8_t)(0x04 + c - 'A');
        *shift = true;
        return true;
    }
    for (int i = 0; plain[i] != '\0'; i++) {
        if (c == plain[i] || c == shifted[i]) {
            *hid = (uint8_t)(0x1E + i);
            *shift = c != plain[i];
            return true;
        }
    }
    return false;
}

static void tap(uint8_t hid)
{
    input_key(hid, true);
    input_key(hid, false);
    comm_test_uart_send(nullptr, 0);
    card_to_remote();
}

static void tap_with(uint8_t modifier, uint8_t hid)
{
    input_key(modifier, true);
    tap(hid);
    input_key(modifier, false);
    comm_test_uart_send(nullptr, 0);
}

static void type(const char *text)
{
    for (const char *c = text; *c != '\0'; c++) {
        uint8_t hid;
        bool shift;
        if (!ascii_key(*c, &hid, &shift)) {
            fprintf(stderr, "compat: can't type 0x%02x\n", (unsigned char)*c);
            CHECK(false);
            continue;
        }
        if (shift)
            tap_with(KEY_LSHIFT, hid);
        else
            tap(hid);
    }
}

static void ctrl(char letter)
{
    tap_with(KEY_LCTRL, (uint8_t)(0x04 + letter - 'a'));
}

// The pointer to the middle of a cell (cell size from the font in use).
static void point_at(int row, int col)
{
    const Font *f = fonts_get(terminal_settings()->font);
    int cols = card.width / f->width, rows = card.height / f->height;
    int x = (card.width - cols * f->width) / 2 + col * f->width + f->width / 2;
    int y = (card.height - rows * f->height) / 2 + row * f->height + f->height / 2;
    input_mouse_report(-32768, -32768, 0, 0);   // to the top-left corner
    input_mouse_report((int16_t)x, (int16_t)y, 0, 0);
}

static void click(int row, int col)
{
    point_at(row, col);
    input_mouse_report(0, 0, 0, BUTTON_LEFT);
    input_mouse_report(0, 0, 0, 0);
    comm_test_uart_send(nullptr, 0);
    card_to_remote();
}

static void wheel(int notches)
{
    input_mouse_report(0, 0, (int8_t)notches, 0);
    comm_test_uart_send(nullptr, 0);
    card_to_remote();
}

// ---- checks --------------------------------------------------------------

// Escape-sequence fragments that show up as text when the terminal (or the
// program) gets a sequence wrong: an ESC, "^[", or CSI-shaped text such as
// "[?1;2c", "[24;80R" or "[0m".
static bool looks_like_leak(const char *line, int *at)
{
    for (int i = 0; line[i] != '\0'; i++) {
        *at = i;
        if (line[i] == '\x1b' || (line[i] == '^' && line[i + 1] == '['))
            return true;
        if (line[i] != '[')
            continue;
        int j = i + 1;
        if (line[j] == '?' || line[j] == '>')
            j++;
        int digits = 0;
        while ((line[j] >= '0' && line[j] <= '9') || line[j] == ';')
            j++, digits++;
        if (digits > 0 && strchr("ABCDHJKRcmnqtu~", line[j]) != nullptr && line[j] != '\0')
            return true;
    }
    return false;
}

static void check_no_leaks(const char *step)
{
    int rows, cols;
    vterm_get_size(remote.shadow, &rows, &cols);
    VTermScreen *screen = vterm_obtain_screen(remote.shadow);
    for (int row = 0; row < rows; row++) {
        char line[1024];
        VTermRect r = { .start_row = row, .end_row = row + 1, .start_col = 0, .end_col = cols };
        size_t n = vterm_screen_get_text(screen, line, sizeof line - 1, r);
        line[n] = '\0';
        int at;
        if (looks_like_leak(line, &at)) {
            fprintf(stderr, "compat: %s: escape sequence on screen, row %d col %d: \"%s\"\n", step,
                    row, at, line);
            CHECK(false);
        }
    }
}

// The cursor comes back once the input pauses (the test clock moves only
// with VSyncs); a whole blink cycle (60 VSyncs) keeps the blink phase.
static void show_cursor(void)
{
    for (int i = 0; i < 60; i++) {
        output_frame();
        comm_poll();
    }
}

static void check_step(const char *reference)
{
    settle();
    show_cursor();
    check_no_leaks(reference);
    CHECK(reference_match(&card, reference));
}

// ---- setup ---------------------------------------------------------------

static void start_card(void)
{
    TerminalSettings s = terminal_default_settings;
    s.bell = TERMINAL_BELL_AUDIBLE;   // a visual flash would need VSyncs to end
    terminal_set_settings(&s);
    fb_free(&card);
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(input_start(&card));
    CHECK(comm_init(&card));
    input_keyboard_connected(true);
    input_mouse_connected(true);
    CHECK(comm_start_terminal());
    uint8_t discard[64];
    while (comm_test_uart_take(discard, sizeof discard) > 0) {
    }
}

static void write_file(const char *name, const char *text)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", tools_dir, name);
    FILE *f = fopen(path, "w");
    if (f == nullptr || fputs(text, f) < 0) {
        fprintf(stderr, "compat: cannot write %s\n", path);
        exit(1);
    }
    fclose(f);
}

static const char tmux_conf[] =
    "set -g status-style bg=blue,fg=white\n"
    "set -g status-left '[compat] '\n"
    "set -g status-right ''\n"
    "set -g window-status-format '#I'\n"
    "set -g window-status-current-format '#I*'\n"
    "set -g window-status-current-style default\n"   // tmux 3.8 underlines it by default
    "set -g mouse on\n"
    "set -g escape-time 10\n"
    "set -g assume-paste-time 0\n"   // keys typed this fast would count as a paste
    "set -g default-shell /bin/sh\n"
    // tmux 3.8 drops PS1 from the panes' environment, so the shell gets it here.
    "set -g default-command \"env PS1='$ ' /bin/sh\"\n";

static const char sample_c[] =
    "/* A sample file for the Neovim compatibility test. */\n"
    "#include <stdio.h>\n"
    "\n"
    "static int square(int n)\n"
    "{\n"
    "    return n * n;\n"
    "}\n"
    "\n"
    "int main(void)\n"
    "{\n"
    "    for (int i = 0; i < 40; i++)\n"
    "        printf(\"%d squared is %d\\n\", i, square(i));\n"
    "    return 0;\n"
    "}\n";

// Long enough to scroll: the sample, then numbered lines.
static void write_sample(void)
{
    static char text[8192];
    snprintf(text, sizeof text, "%s", sample_c);
    for (int i = 1; i <= 80; i++) {
        char line[64];
        snprintf(line, sizeof line, "/* line %d of the padding */\n", i);
        strcat(text, line);
    }
    write_file("sample.c", text);
}

// ---- tmux ----------------------------------------------------------------

static void test_tmux(void)
{
    start_card();
    char conf[512];
    snprintf(conf, sizeof conf, "%s/tmux.conf", tools_dir);
    char *argv[] = { tmux_path, "-f", conf, "-L", "compat", "new-session", nullptr };
    remote_start(argv, 34, 91);
    settle();

    // Panes: split right, then split the right pane down; colors in each.
    type("sh colors.sh\n");   // a script: typed escape sequences would trip the leak check
    ctrl('b');
    type("%");
    settle();
    type("echo right pane\n");
    ctrl('b');
    type("\"");
    settle();
    type("seq 1 40\n");   // scrolls inside a pane: a scroll region with side margins
    check_step("compat_tmux_panes");

    // The mouse picks the left pane.
    click(5, 10);
    settle();
    type("echo clicked\n");
    check_step("compat_tmux_mouse");

    // A new font from the setup menu: the card restarts at 80x30 and sends a
    // size report; the pty follows and tmux redraws everything.
    tap_with(KEY_LCTRL, KEY_F12);
    tap(0x4F);   // Right: fortuna 7x14 -> toshiba 8x15
    tap(0x4F);   // -> vga 8x16
    tap(KEY_ESCAPE);
    check_step("compat_tmux_resize");

    type("exit\n");
    settle();
    type("exit\n");
    settle();
    type("exit\n");
    settle();
    remote_stop();
}

// ---- Neovim --------------------------------------------------------------

static void test_nvim(void)
{
    start_card();
    write_sample();
    char *argv[] = { nvim_path, "--clean", "-n", "-i", "NONE", "sample.c", nullptr };
    remote_start(argv, 34, 91);
    check_step("compat_nvim_open");

    // The visual bell (Esc in normal mode rings it): reverse video on and
    // off; the screen must come back exactly.
    type(":set belloff= visualbell\n");
    settle();
    static uint8_t before[FB_MAX_STRIDE * FB_MAX_HEIGHT];
    memcpy(before, card.pixels, sizeof before);
    tap(KEY_ESCAPE);
    settle();
    CHECK(memcmp(card.pixels, before, (size_t)card.stride * (size_t)card.height) == 0);

    // Split, then go to the end in the right window and add a line.
    type(":vsplit\n");
    settle();
    type("G");
    type("oint added = 1;");
    tap(KEY_ESCAPE);
    check_step("compat_nvim_split_edit");

    // Mouse: a click puts the cursor in the left window, the wheel scrolls it.
    click(8, 12);
    settle();
    point_at(8, 12);
    wheel(-3);
    check_step("compat_nvim_mouse");

    type(":qa!\n");
    settle();
    remote_stop();
}

int main(void)
{
    if (!find_program("tmux", tmux_path, sizeof tmux_path)
        || !find_program("nvim", nvim_path, sizeof nvim_path)) {
        printf("compat: tmux or nvim not installed, skipped\n");
        return SKIP;
    }
    char cwd[160];   // the test's build directory; short enough for tmux's socket path
    if (getcwd(cwd, sizeof cwd) == nullptr) {
        fprintf(stderr, "compat: getcwd: %s\n", strerror(errno));
        return 1;
    }
    snprintf(tools_dir, sizeof tools_dir, "%s/compat-XXXXXX", cwd);
    if (mkdtemp(tools_dir) == nullptr) {
        fprintf(stderr, "compat: mkdtemp: %s\n", strerror(errno));
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);
    write_file("tmux.conf", tmux_conf);
    write_file("colors.sh", "printf '\\033[31mred \\033[42mgreen\\033[m \\033[1mbold\\033[m\\n'\n");

    // The leak detector itself: fragments found, ordinary brackets not.
    int at;
    CHECK(looks_like_leak("$ ^[[?1;2c", &at) && looks_like_leak("x 1b[24;80R", &at));
    CHECK(looks_like_leak("\x1b", &at) && looks_like_leak("text[0m", &at));
    CHECK(!looks_like_leak("[compat] 0*", &at) && !looks_like_leak("a[1] = b[i];", &at));

    test_tmux();
    test_nvim();

    char cleanup[1024];
    snprintf(cleanup, sizeof cleanup, "TMUX_TMPDIR=%s %s -L compat kill-server 2>/dev/null; rm -rf %s",
             tools_dir, tmux_path, tools_dir);
    if (system(cleanup) != 0) {
        // no server left is fine
    }
    fb_free(&card);
    return check_exit_code();
}
