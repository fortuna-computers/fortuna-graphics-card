// Terminal (tasks 9.1-9.5, 9.9) on the test emulator: the test plays the
// remote computer on the UART (comm_test_uart_send / _take) and the user on
// the keyboard (input_key).
#include "check.h"

#include "config/config.h"
#include "reference.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "fonts/fonts.h"
#include "fortuna_client.h"
#include "framebuffer/corner_dots.h"
#include "framebuffer/pointer.h"
#include "input/input.h"
#include "input/input_core.h"
#include "output/output.h"
#include "output_test.h"
#include "terminal/terminal.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

enum {
    ROWS = 34,
    COLS = 91,
    CELL_W = 7,
    CELL_H = 14,
    X0 = 1,   // (640 - 91 * 7) / 2
    Y0 = 2,   // (480 - 34 * 14) / 2
    LIME = 6,
    BLINK_VSYNCS = 30,
    REPEAT_DELAY_VSYNCS = 30,
    REPEAT_VSYNCS = 2,
};

enum {
    KEY_A = 0x04,
    KEY_B = 0x05,
    KEY_C = 0x06,
    KEY_X = 0x1B,
    KEY_ENTER = 0x28,
    KEY_ESCAPE = 0x29,
    KEY_BACKSPACE = 0x2A,
    KEY_TAB = 0x2B,
    KEY_F1 = 0x3A,
    KEY_F5 = 0x3E,
    KEY_F12 = 0x45,
    KEY_HOME = 0x4A,
    KEY_PAGE_UP = 0x4B,
    KEY_DELETE = 0x4C,
    KEY_RIGHT = 0x4F,
    KEY_LEFT = 0x50,
    KEY_DOWN = 0x51,
    KEY_UP = 0x52,
    KEY_NUM_LOCK = 0x53,
    KEY_KP_ENTER = 0x58,
    KEY_KP_1 = 0x59,
    KEY_KP_5 = 0x5D,
    KEY_KP_PERIOD = 0x63,
    KEY_LCTRL = 0xE0,
    KEY_LSHIFT = 0xE1,
    KEY_LALT = 0xE2,
    KEY_LSUPER = 0xE3,
};

static Framebuffer card;
static uint32_t start_vsync;   // when the terminal started: blink phases count from here

static void uart_send(const char *text)
{
    comm_test_uart_send((const uint8_t *)text, strlen(text));
}

// What the card sent on the UART since the last call, as a C string.
static const char *uart_reply(void)
{
    static char reply[512];
    size_t n = comm_test_uart_take((uint8_t *)reply, sizeof reply - 1);
    reply[n] = '\0';
    return reply;
}

static void start_terminal(void)
{
    terminal_set_settings(&terminal_default_settings);   // an earlier test may have changed them
    fb_free(&card);
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(input_start(&card));
    CHECK(comm_init(&card));
    uart_reply();   // anything left by an earlier test
    CHECK(comm_start_terminal());
    start_vsync = output_vsync_count();
}

// Runs the card for n VSyncs (the test output's frames).
static void run_vsyncs(int n)
{
    for (int i = 0; i < n; i++) {
        output_frame();
        comm_poll();
    }
}

// Runs the card until the blink phase is "on" (cursor and blinking text shown).
static void run_to_blink_on(void)
{
    while ((output_vsync_count() - start_vsync) / BLINK_VSYNCS % 2 != 0)
        run_vsyncs(1);
}

static void spi_send(const uint8_t *bytes, int len)
{
    CHECK(len > 0);
    if (len > 0)
        comm_test_transfer(bytes, nullptr, (size_t)len);
}

static uint8_t info_mode(void)
{
    uint8_t b[1];
    spi_send(b, fc_info(b, sizeof b));
    uint8_t tx[FC_EVENT_MAX_SIZE], rx[FC_EVENT_MAX_SIZE];
    memset(tx, 0xFF, sizeof tx);
    comm_test_transfer(tx, rx, sizeof tx);
    CHECK(rx[0] == 3);   // info
    return rx[3];
}

static int cell_x(int col)
{
    return X0 + col * CELL_W;
}

static int cell_y(int row)
{
    return Y0 + row * CELL_H;
}

// Pixels of one color inside a cell.
static int count_in_cell(int row, int col, uint8_t color)
{
    int n = 0;
    for (int y = 0; y < CELL_H; y++)
        for (int x = 0; x < CELL_W; x++)
            n += fb_get_pixel(&card, (int16_t)(cell_x(col) + x), (int16_t)(cell_y(row) + y)) == color;
    return n;
}

static bool same_pixels(const uint8_t *a, const uint8_t *b)
{
    return memcmp(a, b, (size_t)card.stride * (size_t)card.height) == 0;
}

// ---- start, mode, size --------------------------------------------------

static void test_start(void)
{
    start_terminal();
    CHECK(strcmp(uart_reply(), "\033[8;34;91t") == 0);   // size report at start
    CHECK(info_mode() == 0x00);
    CHECK(card.width == 640 && card.height == 480 && !fb_is_double(&card));
    // A green block cursor at the top-left cell, the rest black.
    CHECK(count_in_cell(0, 0, LIME) == CELL_W * CELL_H);
    CHECK(count_in_cell(0, 1, 0) == CELL_W * CELL_H);
    // The 640x480 margins (1 px left, 2 px top) stay black.
    CHECK(fb_get_pixel(&card, 0, 2) == 0 && fb_get_pixel(&card, 1, 1) == 0);
}

static void test_size_query(void)
{
    start_terminal();
    uart_reply();
    uart_send("\033[18t");
    CHECK(strcmp(uart_reply(), "\033[8;34;91t") == 0);
    // Other window operations are ignored, not drawn.
    uart_send("\033[14t\033[22;0t");
    CHECK(strcmp(uart_reply(), "") == 0);
    CHECK(count_in_cell(0, 1, 0) == CELL_W * CELL_H);
}

// ---- drawing ---------------------------------------------------------------

static void test_text_and_colors(void)
{
    start_terminal();
    uart_send("Fortuna terminal: \033[1mbold\033[m \033[3mitalic\033[m \033[4munderline\033[m "
              "\033[9mstrike\033[m \033[7minverse\033[m \033[5mblink\033[m "
              "\033[1;3;4mall three\033[m\r\n\r\n");
    for (int i = 0; i < 8; i++) {
        char seq[64];
        snprintf(seq, sizeof seq, "\033[%dm color %d \033[%dm bright %d \033[m", 30 + i, i, 90 + i,
                 8 + i);
        uart_send(seq);
        uart_send("\r\n");
    }
    for (int i = 0; i < 8; i++) {
        char seq[64];
        snprintf(seq, sizeof seq, "\033[%d;30m bg %d \033[%d;30m bg %d \033[m ", 40 + i, i, 100 + i,
                 8 + i);
        uart_send(seq);
    }
    uart_send("\r\n\r\n256 colors: ");
    for (int i = 16; i < 256; i += 12) {
        char seq[32];
        snprintf(seq, sizeof seq, "\033[48;5;%dm  ", i);
        uart_send(seq);
    }
    uart_send("\033[m\r\ntrue color: \033[38;2;255;128;0morange \033[38;2;0;0;255mblue "
              "\033[38;2;128;128;128mgray \033[38;2;20;20;20mblack\033[m\r\n");
    uart_send("box: \033(0lqqk\033(B \xe2\x94\x8c\xe2\x94\x80\xe2\x94\x90 Latin-1: \xc3\xa3\xc3\xa7\xc3\xa9 "
              "missing: \xe2\x82\xbf\r\n$ ");
    CHECK(reference_match(&card, "terminal_text"));
}

// Each style pair redraws the screen (a running terminal applies it at
// once), so each gets its own reference.
static void test_bold_and_italic_styles(void)
{
    const struct {
        TerminalBold bold;
        TerminalItalic italic;
        const char *reference;
    } styles[] = {
        { TERMINAL_BOLD_SHIFT, TERMINAL_ITALIC_THIRDS, "terminal_style_shift_thirds" },
        { TERMINAL_BOLD_SHIFT_DOWN, TERMINAL_ITALIC_HALVES, "terminal_style_down_halves" },
        { TERMINAL_BOLD_BRIGHT, TERMINAL_ITALIC_OFF, "terminal_style_bright_off" },
    };
    for (size_t i = 0; i < sizeof styles / sizeof styles[0]; i++) {
        start_terminal();
        uart_send("\033[1mBold\033[m \033[3mItalic\033[m \033[1;3mBoth\033[m "
                  "\033[1;31mRed\033[m \033[1;37mWhite\033[m \033[1;4;9mWAVY\033[m");
        TerminalSettings s = terminal_default_settings;
        s.bold = styles[i].bold;
        s.italic = styles[i].italic;
        terminal_set_settings(&s);
        CHECK(reference_match(&card, styles[i].reference));
    }
}

// Only the cells that change are drawn: one character costs its cell plus
// the cursor's (off and on), never the whole screen.
static void test_damage_only(void)
{
    start_terminal();
    uart_send("some text on the first line\r\n");
    uint64_t before = card.pixels_drawn;
    uart_send("x");
    uint64_t drawn = card.pixels_drawn - before;
    CHECK(drawn > 0 && drawn <= 4 * CELL_W * CELL_H);
}

// A scroll moves pixel rows instead of drawing again: the new bottom line
// costs about one line of cells, not a screen.
static void test_scroll(void)
{
    start_terminal();
    for (int i = 1; i <= ROWS + 5; i++) {
        char line[32];
        snprintf(line, sizeof line, "line %d\r\n", i);
        uart_send(line);
    }
    CHECK(reference_match(&card, "terminal_scroll"));
    uint64_t before = card.pixels_drawn;
    uart_send("\n");
    CHECK(card.pixels_drawn - before <= (uint64_t)(COLS + 4) * CELL_W * CELL_H);

    // A scroll region narrower than the screen (left/right margins) is
    // redrawn instead; the picture must match all the same.
    start_terminal();
    uart_send("\033[?69h\033[3;5s");   // DECLRMM on, columns 3-5
    for (int i = 0; i < 3; i++)
        uart_send("abcdefgh\r\n");
    uart_send("\033[1;3r\033[3;3H\n");   // scroll rows 1-3 inside the margins
    CHECK(reference_match(&card, "terminal_scroll_region"));
}

// Escape sequences split across UART reads still work; unknown ones are
// swallowed, never drawn.
static void test_split_and_unknown_sequences(void)
{
    start_terminal();
    uart_send("A\033[31mB\033[mC");
    static uint8_t whole[FB_MAX_STRIDE * FB_MAX_HEIGHT];
    memcpy(whole, card.pixels, sizeof whole);

    start_terminal();
    const char *pieces[] = { "A\033", "[", "3", "1", "mB\033[", "m", "C" };
    for (size_t i = 0; i < sizeof pieces / sizeof pieces[0]; i++)
        uart_send(pieces[i]);
    CHECK(same_pixels(card.pixels, whole));

    start_terminal();
    uart_send("A\033[?9999z\033]0;a title\a\033P+q544e\033\\\033[31mB\033_apc\033\\\033[>5;1;2z\033[mC");
    CHECK(same_pixels(card.pixels, whole));

    // UTF-8 split between reads.
    start_terminal();
    uart_send("\xc3");
    uart_send("\xa3");
    CHECK(count_in_cell(0, 0, 15) > 0);   // ã drawn in white
    CHECK(count_in_cell(0, 1, LIME) == CELL_W * CELL_H);   // cursor after one cell
}

// libvterm keeps one character per cell (src/CMakeLists.txt): a combining
// character is dropped and the base character stays, without taking a cell.
static void test_combining_characters(void)
{
    start_terminal();
    uart_send("ex");
    static uint8_t plain[FB_MAX_STRIDE * FB_MAX_HEIGHT];
    memcpy(plain, card.pixels, sizeof plain);

    start_terminal();
    uart_send("e\xcc\x81x");                      // e + U+0301 combining acute, then x
    CHECK(same_pixels(card.pixels, plain));
    uart_send("\xcc\x81\xcc\x88\xcc\xa3\xcc\x83");   // a pile of combining marks on x
    CHECK(same_pixels(card.pixels, plain));
    CHECK(count_in_cell(0, 2, LIME) == CELL_W * CELL_H);   // the cursor didn't move
}

// Wide characters (task 9.7): two cells, each the replacement character in
// the character's colors; the cursor lands after both.
static void test_wide_characters(void)
{
    start_terminal();
    uart_send("\xef\xbf\xbd\xef\xbf\xbd");   // two U+FFFD: what each half must look like
    static uint8_t two_replacements[FB_MAX_STRIDE * FB_MAX_HEIGHT];
    memcpy(two_replacements, card.pixels, sizeof two_replacements);

    start_terminal();
    uart_send("\xe4\xb8\xad");   // U+4E2D, a CJK ideograph: two cells
    CHECK(same_pixels(card.pixels, two_replacements));

    // Emoji, in color, with a narrow character on each side; the right
    // half's stale pen (red, from an earlier write) must not show.
    start_terminal();
    uart_send("\033[31mxxx\r\033[m\033[32;44ma\xf0\x9f\x98\x80" "b\033[m");   // U+1F600
    CHECK(count_in_cell(0, 1, 0x3) > 0 && count_in_cell(0, 2, 0x3) > 0);   // blue background
    CHECK(count_in_cell(0, 1, 0x4) > 0 && count_in_cell(0, 2, 0x4) > 0);   // green ink
    CHECK(count_in_cell(0, 2, 0x8) == 0);                                  // no red
    CHECK(count_in_cell(0, 4, LIME) == CELL_W * CELL_H);                   // cursor after "b"

    // Overwriting the left half erases the whole wide character.
    uart_send("\033[H\033[1Cz");
    CHECK(count_in_cell(0, 2, 0x3) == 0);
}

// ---- bell (task 9.8) ---------------------------------------------------

static void test_visual_bell(void)
{
    // What the screen must look like afterwards: the same text, no bell.
    start_terminal();
    uart_send("\033[31mred\033[m text!");
    run_vsyncs(9);
    static uint8_t expected[FB_MAX_STRIDE * FB_MAX_HEIGHT];
    memcpy(expected, card.pixels, sizeof expected);

    start_terminal();
    uart_send("\033[31mred\033[m text");
    int bells = output_test_bell_count();
    uart_send("\a");
    CHECK(output_test_bell_count() == bells);              // no beep
    CHECK(fb_get_pixel(&card, 0, 0) == 15);                // margins inverted too
    CHECK(count_in_cell(0, 20, 15) == CELL_W * CELL_H);    // an empty cell: black becomes white
    CHECK(count_in_cell(0, 0, 8 ^ 15) > 0);                // red ink inverted

    // Text arriving during the flash is drawn inverted, so the end restores
    // the screen exactly, text included.
    uart_send("!");
    run_vsyncs(3);
    uart_send("\a");   // a second bell restarts the 100 ms
    run_vsyncs(5);
    CHECK(count_in_cell(0, 20, 15) == CELL_W * CELL_H);    // still inverted
    run_vsyncs(1);
    CHECK(same_pixels(card.pixels, expected));
}

// Reverse video (DECSCNM), Neovim's visual bell: inverted pixels, not a
// redraw of every cell.
static void test_reverse_video(void)
{
    start_terminal();
    uart_send("\033[31mred\033[m text");
    static uint8_t before[FB_MAX_STRIDE * FB_MAX_HEIGHT];
    memcpy(before, card.pixels, sizeof before);

    uint64_t drawn = card.pixels_drawn;
    uart_send("\033[?25l\033[?5h\033[?25h");    // what nvim sends
    CHECK(card.pixels_drawn - drawn < 4 * CELL_W * CELL_H);   // the cursor, not 3094 cells
    CHECK(fb_get_pixel(&card, 0, 0) == 15);
    CHECK(count_in_cell(0, 20, 15) == CELL_W * CELL_H);
    CHECK(count_in_cell(0, 0, 8 ^ 15) > 0);

    // Text in the same chunk as the switch, and after: drawn inverted.
    uart_send("!\033[?5h");
    CHECK(count_in_cell(0, 8, 0) > 0 && count_in_cell(0, 8, 15) > 0);

    // Split across chunks, and the bell's flash on top: all comes back.
    uart_send("\a");               // flash: inverted twice = normal
    CHECK(count_in_cell(0, 20, 0) == CELL_W * CELL_H);
    uart_send("\033[?");
    uart_send("5l");
    CHECK(count_in_cell(0, 20, 15) == CELL_W * CELL_H);   // reverse off, flash still on
    uart_send("\033[D\033[K");    // erase the "!" again
    run_vsyncs(2 * BLINK_VSYNCS);   // the flash ends; same blink phase as before
    CHECK(same_pixels(card.pixels, before));
}

static void test_audible_bell(void)
{
    start_terminal();
    TerminalSettings s = *terminal_settings();
    s.bell = TERMINAL_BELL_AUDIBLE;
    terminal_set_settings(&s);
    uart_send("text");
    static uint8_t before[FB_MAX_STRIDE * FB_MAX_HEIGHT];
    memcpy(before, card.pixels, sizeof before);
    int bells = output_test_bell_count();
    uart_send("\a");
    CHECK(output_test_bell_count() == bells + 1);
    CHECK(same_pixels(card.pixels, before));
}

// ---- cursor ----------------------------------------------------------------

static void test_cursor(void)
{
    start_terminal();
    uart_send("ab");
    CHECK(count_in_cell(0, 2, LIME) == CELL_W * CELL_H);
    CHECK(count_in_cell(0, 1, LIME) == 0);   // the old place is clean

    // Blinks every 30 VSyncs.
    run_vsyncs(BLINK_VSYNCS);
    CHECK(count_in_cell(0, 2, LIME) == 0);
    run_vsyncs(BLINK_VSYNCS);
    CHECK(count_in_cell(0, 2, LIME) == CELL_W * CELL_H);

    // DECSCUSR: 4 = steady underline, 6 = steady bar, 1 = blinking block.
    uart_send("\033[4 q");
    CHECK(count_in_cell(0, 2, LIME) == 2 * CELL_W);
    run_vsyncs(BLINK_VSYNCS);
    CHECK(count_in_cell(0, 2, LIME) == 2 * CELL_W);   // steady
    uart_send("\033[6 q");
    CHECK(count_in_cell(0, 2, LIME) == 2 * CELL_H);
    uart_send("\033[1 q");
    run_to_blink_on();
    CHECK(count_in_cell(0, 2, LIME) == CELL_W * CELL_H);

    // Moving it over text: the block shows the character in the cell's
    // background color; leaving restores the character.
    uart_send("\033[1;1H");
    CHECK(count_in_cell(0, 0, LIME) > 0 && count_in_cell(0, 0, 0) > 0);
    CHECK(count_in_cell(0, 2, LIME) == 0);
    uart_send("\033[1;3H");
    CHECK(count_in_cell(0, 0, LIME) == 0 && count_in_cell(0, 0, 15) > 0);

    // Hidden (DECTCEM) and shown again.
    uart_send("\033[?25l");
    CHECK(count_in_cell(0, 2, LIME) == 0);
    run_vsyncs(2 * BLINK_VSYNCS);
    CHECK(count_in_cell(0, 2, LIME) == 0);
    uart_send("\033[?25h");
    run_to_blink_on();
    CHECK(count_in_cell(0, 2, LIME) == CELL_W * CELL_H);
}

static void test_blinking_text(void)
{
    start_terminal();
    uart_send("\033[5mB\033[m \033[5;7mI\033[m");
    CHECK(count_in_cell(0, 0, 15) > 0);
    CHECK(count_in_cell(0, 2, 15) > 0 && count_in_cell(0, 2, 0) > 0);   // inverse: white cell, black ink
    run_vsyncs(BLINK_VSYNCS);
    CHECK(count_in_cell(0, 0, 0) == CELL_W * CELL_H);   // hidden phase: background only
    CHECK(count_in_cell(0, 2, 15) == CELL_W * CELL_H);
    run_vsyncs(BLINK_VSYNCS);
    CHECK(count_in_cell(0, 0, 15) > 0);
}

// ---- keys ------------------------------------------------------------------

static const char *press(uint8_t hid)
{
    input_key(hid, true);
    input_key(hid, false);
    comm_test_uart_send(nullptr, 0);   // runs the card
    return uart_reply();
}

static const char *press_with(uint8_t modifier, uint8_t hid)
{
    input_key(modifier, true);
    input_key(hid, true);
    input_key(hid, false);
    input_key(modifier, false);
    comm_test_uart_send(nullptr, 0);
    return uart_reply();
}

static void test_keys(void)
{
    start_terminal();
    input_keyboard_connected(true);
    uart_reply();

    CHECK(strcmp(press(KEY_A), "a") == 0);
    CHECK(strcmp(press_with(KEY_LSHIFT, KEY_A), "A") == 0);
    CHECK(strcmp(press_with(KEY_LCTRL, KEY_C), "\x03") == 0);
    CHECK(strcmp(press_with(KEY_LALT, KEY_X), "\033x") == 0);
    CHECK(strcmp(press_with(KEY_LSUPER, KEY_X), "x") == 0);
    CHECK(strcmp(press(KEY_ENTER), "\r") == 0);
    CHECK(strcmp(press(KEY_ESCAPE), "\033") == 0);
    CHECK(strcmp(press(KEY_BACKSPACE), "\x7f") == 0);
    CHECK(strcmp(press(KEY_TAB), "\t") == 0);
    CHECK(strcmp(press_with(KEY_LSHIFT, KEY_TAB), "\033[Z") == 0);
    CHECK(strcmp(press(KEY_UP), "\033[A") == 0);
    CHECK(strcmp(press_with(KEY_LCTRL, KEY_RIGHT), "\033[1;5C") == 0);
    CHECK(strcmp(press(KEY_HOME), "\033[H") == 0);
    CHECK(strcmp(press(KEY_DELETE), "\033[3~") == 0);
    CHECK(strcmp(press(KEY_PAGE_UP), "\033[5~") == 0);
    CHECK(strcmp(press(KEY_F1), "\033OP") == 0);
    CHECK(strcmp(press(KEY_F5), "\033[15~") == 0);
    CHECK(strcmp(press(KEY_F12), "\033[24~") == 0);
    CHECK(strcmp(press(KEY_LSHIFT), "") == 0);   // a modifier alone sends nothing

    // Keypad: Num Lock is on at start.
    CHECK(strcmp(press(KEY_KP_1), "1") == 0);
    CHECK(strcmp(press(KEY_KP_ENTER), "\r") == 0);   // as the main Enter (xterm)

    // The remote program's modes: application cursor keys and keypad.
    uart_send("\033[?1h\033=");
    CHECK(strcmp(press(KEY_UP), "\033OA") == 0);
    CHECK(strcmp(press(KEY_KP_1), "\033Oq") == 0);
    uart_send("\033[?1l\033>");
    CHECK(strcmp(press(KEY_UP), "\033[A") == 0);

    // Num Lock off: the keypad navigates; 5 sends nothing.
    press(KEY_NUM_LOCK);
    CHECK(strcmp(press(KEY_KP_1), "\033[F") == 0);
    CHECK(strcmp(press(KEY_KP_5), "") == 0);
    press(KEY_NUM_LOCK);

    // Typing doesn't draw by itself: the remote computer echoes.
    CHECK(count_in_cell(0, 1, 15) == 0);
}

static void hold(uint8_t hid, bool down)
{
    input_key(hid, down);
    comm_test_uart_send(nullptr, 0);
}

// Typing restarts the blink: the cursor shows at once and stays for a full
// half second.
static void test_key_restarts_blink(void)
{
    start_terminal();
    input_keyboard_connected(true);
    uart_send("ab");
    run_vsyncs(BLINK_VSYNCS);
    CHECK(count_in_cell(0, 2, LIME) == 0);   // hidden phase
    hold(KEY_A, true);
    hold(KEY_A, false);
    CHECK(count_in_cell(0, 2, LIME) == CELL_W * CELL_H);
    run_vsyncs(BLINK_VSYNCS - 1);
    CHECK(count_in_cell(0, 2, LIME) == CELL_W * CELL_H);
    run_vsyncs(1);
    CHECK(count_in_cell(0, 2, LIME) == 0);
    uart_reply();
}

// Task 2.5: the held key repeats after half a second, then about 30 per
// second, only in terminal mode.
static void test_key_repeat(void)
{
    start_terminal();
    input_keyboard_connected(true);
    uart_reply();

    hold(KEY_A, true);
    CHECK(strcmp(uart_reply(), "a") == 0);
    run_vsyncs(REPEAT_DELAY_VSYNCS - 1);
    CHECK(strcmp(uart_reply(), "") == 0);
    run_vsyncs(1);
    CHECK(strcmp(uart_reply(), "a") == 0);
    run_vsyncs(5 * REPEAT_VSYNCS);
    CHECK(strcmp(uart_reply(), "aaaaa") == 0);
    hold(KEY_A, false);
    run_vsyncs(REPEAT_DELAY_VSYNCS);
    CHECK(strcmp(uart_reply(), "") == 0);

    // A second key takes over; letting go of the first doesn't stop it.
    hold(KEY_A, true);
    run_vsyncs(10);
    hold(KEY_B, true);
    hold(KEY_A, false);
    CHECK(strcmp(uart_reply(), "ab") == 0);
    run_vsyncs(REPEAT_DELAY_VSYNCS + REPEAT_VSYNCS);
    CHECK(strcmp(uart_reply(), "bb") == 0);
    hold(KEY_B, false);

    // Special keys repeat too, with their modifiers.
    hold(KEY_LCTRL, true);
    hold(KEY_RIGHT, true);
    run_vsyncs(REPEAT_DELAY_VSYNCS);
    CHECK(strcmp(uart_reply(), "\033[1;5C\033[1;5C") == 0);

    // Letting go of a modifier ends the repeat (it would send a stale key).
    hold(KEY_LCTRL, false);
    run_vsyncs(REPEAT_DELAY_VSYNCS);
    CHECK(strcmp(uart_reply(), "") == 0);
    hold(KEY_RIGHT, false);

    // Pressing a modifier ends it too, and modifiers and locks never repeat.
    hold(KEY_A, true);
    hold(KEY_LSHIFT, true);
    run_vsyncs(2 * REPEAT_DELAY_VSYNCS);
    CHECK(strcmp(uart_reply(), "a") == 0);
    hold(KEY_LSHIFT, false);
    hold(KEY_A, false);
    hold(KEY_NUM_LOCK, true);
    run_vsyncs(2 * REPEAT_DELAY_VSYNCS);
    hold(KEY_NUM_LOCK, false);
    hold(KEY_NUM_LOCK, true);   // back on
    hold(KEY_NUM_LOCK, false);
    CHECK(strcmp(press(KEY_KP_1), "1") == 0);   // Num Lock toggled exactly twice

    // A late loop sends one repeat, not a burst.
    hold(KEY_A, true);
    uart_reply();
    for (int i = 0; i < 3 * REPEAT_DELAY_VSYNCS; i++)
        output_frame();
    comm_poll();
    CHECK(strcmp(uart_reply(), "a") == 0);
    run_vsyncs(REPEAT_VSYNCS);
    CHECK(strcmp(uart_reply(), "a") == 0);

    // Unplugging the keyboard releases the key.
    input_keyboard_connected(false);
    comm_poll();
    run_vsyncs(REPEAT_DELAY_VSYNCS);
    CHECK(strcmp(uart_reply(), "") == 0);
    input_keyboard_connected(true);
}

// Graphics mode: the host gets one press and one release, never a repeat.
static void test_no_key_repeat_in_graphics(void)
{
    start_terminal();
    input_keyboard_connected(true);
    uart_reply();   // the size report
    uint8_t b[2];
    spi_send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    CHECK(info_mode() == 0x10);   // graphics single buffer, 640x480
    hold(KEY_A, true);
    run_vsyncs(3 * REPEAT_DELAY_VSYNCS);
    hold(KEY_A, false);

    uint8_t tx[64], rx[64];
    memset(tx, 0xFF, sizeof tx);
    comm_test_transfer(tx, rx, sizeof tx);
    FcParser parser;
    fc_parser_init(&parser);
    FcEvent ev;
    int presses = 0, releases = 0;
    for (size_t i = 0; i < sizeof rx; i++)
        if (fc_parser_feed(&parser, rx[i], &ev) && ev.type == FC_EV_KEYBOARD && ev.key.hid == KEY_A)
            ev.pressed ? presses++ : releases++;
    CHECK(presses == 1 && releases == 1);
    CHECK(strcmp(uart_reply(), "") == 0);
}

// ---- modes -----------------------------------------------------------------

// ---- mouse (task 9.6) ----------------------------------------------------

static uint8_t mouse_buttons;   // held, as the last report gave them

// Moves the pointer to pixel (x, y) and runs the card; returns what it sent.
static const char *mouse_to(int x, int y)
{
    input_mouse_report((int16_t)(x - card.pointer.x), (int16_t)(y - card.pointer.y), 0,
                       mouse_buttons);
    comm_test_uart_send(nullptr, 0);
    return uart_reply();
}

static const char *mouse_buttons_now(uint8_t buttons, int8_t wheel)
{
    mouse_buttons = buttons;
    input_mouse_report(0, 0, wheel, buttons);
    comm_test_uart_send(nullptr, 0);
    return uart_reply();
}

static const char *click(int button)
{
    static char both[512];
    strcpy(both, mouse_buttons_now((uint8_t)(1 << button), 0));
    strcat(both, mouse_buttons_now(0, 0));
    return both;
}

// The middle pixel of a cell.
static int mid_x(int col)
{
    return cell_x(col) + CELL_W / 2;
}

static int mid_y(int row)
{
    return cell_y(row) + CELL_H / 2;
}

static void start_mouse_terminal(void)
{
    start_terminal();
    input_mouse_connected(true);
    input_keyboard_connected(true);
    mouse_buttons = 0;
    uart_reply();
}

static void test_mouse_reporting_off(void)
{
    start_mouse_terminal();
    CHECK(strcmp(mouse_to(mid_x(4), mid_y(2)), "") == 0);
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "") == 0);
    CHECK(strcmp(mouse_buttons_now(0, 1), "") == 0);

    // Turned on, then off again.
    uart_send("\033[?1000h\033[?1006h");
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "\033[<0;5;3M\033[<0;5;3m") == 0);
    uart_send("\033[?1000l");
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "") == 0);
}

// Mode 1000 in the default (X10) encoding: CSI M, then button, column and
// row, each plus 32 (cells counted from 1); a release is button 3.
static void test_mouse_x10_encoding(void)
{
    start_mouse_terminal();
    uart_send("\033[?1000h");
    mouse_to(mid_x(4), mid_y(2));
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "\033[M %#\033[M#%#") == 0);
    CHECK(strcmp(mouse_to(mid_x(10), mid_y(5)), "") == 0);   // no motion in mode 1000
}

static void test_mouse_sgr_buttons_and_wheel(void)
{
    start_mouse_terminal();
    uart_send("\033[?1000h\033[?1006h");
    mouse_to(mid_x(4), mid_y(2));
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "\033[<0;5;3M\033[<0;5;3m") == 0);
    CHECK(strcmp(click(INPUT_BUTTON_MIDDLE), "\033[<1;5;3M\033[<1;5;3m") == 0);
    CHECK(strcmp(click(INPUT_BUTTON_RIGHT), "\033[<2;5;3M\033[<2;5;3m") == 0);
    CHECK(strcmp(mouse_buttons_now(0, 1), "\033[<64;5;3M") == 0);
    CHECK(strcmp(mouse_buttons_now(0, -2), "\033[<65;5;3M\033[<65;5;3M") == 0);

    // Modifiers: Shift 4, Alt 8, Ctrl 16 (Super has no encoding).
    // Shift: the card keeps the left and middle buttons (copy and paste),
    // the wheel still goes out.
    input_key(KEY_LSHIFT, true);
    CHECK(strcmp(mouse_buttons_now(0, 1), "\033[<68;5;3M") == 0);
    input_key(KEY_LSHIFT, false);
    input_key(KEY_LCTRL, true);
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "\033[<16;5;3M\033[<16;5;3m") == 0);
    input_key(KEY_LCTRL, false);
    input_key(KEY_LSUPER, true);
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "\033[<0;5;3M\033[<0;5;3m") == 0);
    input_key(KEY_LSUPER, false);
}

// The cell under the pointer: any pixel of a cell gives that cell; the
// margins around the cells (1 pixel left, 2 right, 2 top and bottom) give
// the nearest one.
static void test_mouse_cells_and_margins(void)
{
    start_mouse_terminal();
    uart_send("\033[?1000h\033[?1006h");
    mouse_to(cell_x(7), cell_y(3));
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "\033[<0;8;4M\033[<0;8;4m") == 0);
    mouse_to(cell_x(7) + CELL_W - 1, cell_y(3) + CELL_H - 1);
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "\033[<0;8;4M\033[<0;8;4m") == 0);
    mouse_to(0, 0);
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "\033[<0;1;1M\033[<0;1;1m") == 0);
    mouse_to(card.width - 1, card.height - 1);
    CHECK(strcmp(click(INPUT_BUTTON_LEFT), "\033[<0;91;34M\033[<0;91;34m") == 0);
}

// Mode 1002 reports moves while a button is held, 1003 every move; moves
// within one cell send nothing.
static void test_mouse_motion(void)
{
    start_mouse_terminal();
    uart_send("\033[?1002h\033[?1006h");
    mouse_to(mid_x(4), mid_y(2));
    CHECK(strcmp(mouse_to(mid_x(5), mid_y(2)), "") == 0);   // no button held
    CHECK(strcmp(mouse_buttons_now(1 << INPUT_BUTTON_LEFT, 0), "\033[<0;6;3M") == 0);
    CHECK(strcmp(mouse_to(mid_x(6), mid_y(4)), "\033[<32;7;5M") == 0);
    CHECK(strcmp(mouse_to(mid_x(6) + 1, mid_y(4) + 1), "") == 0);   // same cell
    CHECK(strcmp(mouse_buttons_now(0, 0), "\033[<0;7;5m") == 0);

    uart_send("\033[?1003h");
    CHECK(strcmp(mouse_to(mid_x(8), mid_y(4)), "\033[<35;9;5M") == 0);
}

// ---- copy and paste (task 9.12) -------------------------------------------

enum { WHITE = 15, MULTI_CLICK_VSYNCS = 30 };

// Selected cells are drawn inverted: white on black becomes black on white,
// so the cell's top-left pixel (never part of a glyph) shows it.
static bool highlighted(int row, int col)
{
    return fb_get_pixel(&card, (int16_t)cell_x(col), (int16_t)cell_y(row)) == WHITE;
}

static int highlighted_cells(void)
{
    int n = 0;
    for (int row = 0; row < ROWS; row++)
        for (int col = 0; col < COLS; col++)
            n += highlighted(row, col);
    return n;
}

// Left button down on one cell, dragged to another, up there; returns what
// the card sent. Waits first, so it never counts as a double click.
static const char *drag(int row0, int col0, int row1, int col1)
{
    static char sent[512];
    run_vsyncs(MULTI_CLICK_VSYNCS + 1);
    mouse_to(mid_x(col0), mid_y(row0));
    strcpy(sent, mouse_buttons_now(1 << INPUT_BUTTON_LEFT, 0));
    strcat(sent, mouse_to(mid_x(col1), mid_y(row1)));
    strcat(sent, mouse_buttons_now(0, 0));
    return sent;
}

// n left clicks in a row on one cell.
static const char *clicks(int row, int col, int n)
{
    static char sent[512];
    run_vsyncs(MULTI_CLICK_VSYNCS + 1);
    mouse_to(mid_x(col), mid_y(row));
    sent[0] = '\0';
    for (int i = 0; i < n; i++)
        strcat(sent, click(INPUT_BUTTON_LEFT));
    return sent;
}

static const char *paste_click(void)
{
    return click(INPUT_BUTTON_MIDDLE);
}

static void start_copy_terminal(const char *text)
{
    start_mouse_terminal();
    uart_send(text);
    uart_reply();
}

static void test_drag_copies_and_middle_pastes(void)
{
    start_copy_terminal("hello world\r\nsecond line   \r\nthird");
    CHECK(strcmp(drag(0, 6, 0, 10), "") == 0);   // nothing goes to the remote side
    CHECK(highlighted(0, 6) && highlighted(0, 10));
    CHECK(!highlighted(0, 5) && !highlighted(0, 11));
    CHECK(highlighted_cells() == 5);
    CHECK(strcmp(paste_click(), "world") == 0);
    CHECK(strcmp(paste_click(), "world") == 0);   // the clipboard stays

    // Backwards over three lines: blanks at a line's end go, lines end in
    // CR, the last one has none.
    CHECK(strcmp(drag(2, 2, 0, 6), "") == 0);
    CHECK(highlighted(1, 0) && highlighted(1, COLS - 1) && highlighted(2, 2) && !highlighted(2, 3));
    CHECK(strcmp(paste_click(), "world\rsecond line\rthi") == 0);

    // Past the end of a line: the empty cells add nothing.
    drag(0, 0, 0, 40);
    CHECK(strcmp(paste_click(), "hello world") == 0);
}

static void test_click_without_drag(void)
{
    start_copy_terminal("hello world");
    drag(0, 0, 0, 4);
    CHECK(highlighted_cells() == 5);
    CHECK(strcmp(clicks(0, 8, 1), "") == 0);
    CHECK(highlighted_cells() == 0);               // the highlight goes
    CHECK(strcmp(paste_click(), "hello") == 0);    // the clipboard stays
}

static void test_double_and_triple_click(void)
{
    start_copy_terminal("ls -l ~/src/main.c:12 (ok)\r\nnext");
    clicks(0, 12, 2);
    CHECK(strcmp(paste_click(), "~/src/main.c:12") == 0);
    clicks(0, 23, 2);
    CHECK(strcmp(paste_click(), "ok") == 0);
    clicks(0, 4, 3);
    CHECK(highlighted(0, 0) && highlighted(0, COLS - 1) && !highlighted(1, 0));
    CHECK(strcmp(paste_click(), "ls -l ~/src/main.c:12 (ok)") == 0);
    clicks(0, 4, 4);   // a fourth click starts over
    CHECK(highlighted_cells() == 0);

    // A drag after a double click grows by words.
    run_vsyncs(MULTI_CLICK_VSYNCS + 1);
    mouse_to(mid_x(1), mid_y(0));
    click(INPUT_BUTTON_LEFT);
    mouse_buttons_now(1 << INPUT_BUTTON_LEFT, 0);
    mouse_to(mid_x(7), mid_y(0));
    mouse_buttons_now(0, 0);
    CHECK(strcmp(paste_click(), "ls -l ~/src/main.c:12") == 0);
}

// A line the remote side wrote longer than the screen comes back as one.
static void test_wrapped_line_copies_whole(void)
{
    char line[COLS + 20];
    memset(line, 'x', sizeof line - 1);
    line[sizeof line - 1] = '\0';
    start_copy_terminal(line);
    drag(0, 0, 1, 18);
    CHECK(strcmp(paste_click(), line) == 0);
}

static void test_bracketed_paste(void)
{
    start_copy_terminal("abc");
    drag(0, 0, 0, 2);
    uart_send("\033[?2004h");
    CHECK(strcmp(paste_click(), "\033[200~abc\033[201~") == 0);
    uart_send("\033[?2004l");
    CHECK(strcmp(paste_click(), "abc") == 0);
}

// While the remote program reports the mouse, it gets the buttons; with
// Shift held the card keeps them, release included.
static void test_shift_overrides_mouse_reporting(void)
{
    start_copy_terminal("abc def");
    uart_send("\033[?1002h\033[?1006h");
    uart_reply();
    CHECK(strcmp(drag(0, 0, 0, 2), "\033[<0;1;1M\033[<32;3;1M\033[<0;3;1m") == 0);
    CHECK(highlighted_cells() == 0);

    input_key(KEY_LSHIFT, true);
    CHECK(strcmp(drag(0, 4, 0, 6), "") == 0);
    CHECK(highlighted_cells() == 3);
    CHECK(strcmp(paste_click(), "def") == 0);
    input_key(KEY_LSHIFT, false);
    CHECK(highlighted_cells() == 3);   // Shift alone doesn't take it off
    CHECK(strcmp(paste_click(), "\033[<1;7;1M\033[<1;7;1m") == 0);
    CHECK(strcmp(click(INPUT_BUTTON_RIGHT), "\033[<2;7;1M\033[<2;7;1m") == 0);
}

static void test_highlight_goes_when_text_changes(void)
{
    start_copy_terminal("one two three\r\nfour");
    drag(0, 4, 0, 6);
    uart_send(" five");   // elsewhere: it stays
    CHECK(highlighted_cells() == 3);
    uart_send("\033[1;6HX");   // inside it
    CHECK(highlighted_cells() == 0);
    CHECK(strcmp(paste_click(), "two") == 0);

    // A scroll moves the text: the highlight goes, and doesn't move along.
    drag(1, 0, 1, 3);
    CHECK(highlighted_cells() == 4);
    uart_send("\033[34;1H\r\n");
    CHECK(highlighted_cells() == 0);

    // A key typed takes it off; the key still goes out.
    drag(0, 0, 0, 2);
    CHECK(highlighted_cells() == 3);
    CHECK(strcmp(press(KEY_A), "a") == 0);
    CHECK(highlighted_cells() == 0);
}

// ---- setup menu (task 9.10) and resize (task 9.9) -------------------------

enum {
    ITEM_FONT, ITEM_ASPECT, ITEM_RESOLUTION, ITEM_UART, ITEM_KEYBOARD, ITEM_CURSOR, ITEM_BLINK, ITEM_BOLD, ITEM_ITALIC,
    ITEM_BELL, ITEM_TEXT, ITEM_BACKGROUND, ITEM_LIGHT_GRAY, ITEM_INSET_ROWS, ITEM_INSET_COLS,
    ITEM_MONITOR_AUTO, ITEM_COUNT
};

static const char *open_setup(void)
{
    return press_with(KEY_LCTRL, KEY_F12);
}

// From the first item (where the menu opens), steps an item's value.
static const char *change_item(int item, uint8_t arrow, int steps)
{
    for (int i = 0; i < item; i++)
        press(KEY_DOWN);
    for (int i = 0; i < steps; i++)
        press(arrow);
    return uart_reply();
}

static void test_setup_menu_box(void)
{
    start_terminal();
    input_keyboard_connected(true);
    uart_send("\033[44m$ \033[mls\r\nREADME.md  src  tests\r\n$ ");
    uart_reply();
    CHECK(strcmp(open_setup(), "") == 0);   // Ctrl+F12 isn't sent to the remote side
    for (int i = 0; i < ITEM_UART; i++)
        press(KEY_DOWN);                    // UART speed picked
    CHECK(reference_match(&card, "terminal_setup"));

    // Keys drive the menu, nothing goes out. UART text shows around the box
    // (rows 9-23, columns 29-61), not over it.
    static uint8_t with_box[FB_MAX_STRIDE * FB_MAX_HEIGHT];
    memcpy(with_box, card.pixels, sizeof with_box);
    CHECK(strcmp(press(KEY_A), "") == 0);
    uart_send("\033[17;40Hhidden");
    run_vsyncs(2 * BLINK_VSYNCS);           // no blinking over the box either
    CHECK(same_pixels(card.pixels, with_box));
    uart_send("\033[30;1Hshown");
    CHECK(count_in_cell(29, 0, 15) > 0);

    // Esc closes: the cells under the box come back, with the text that
    // arrived meanwhile.
    CHECK(strcmp(press(KEY_ESCAPE), "") == 0);
    CHECK(count_in_cell(16, 39, 15) > 0);   // "h" of "hidden"
    CHECK(strcmp(press(KEY_A), "a") == 0);  // keys go to the remote side again
}

// Colors, bold, italic and cursor show behind the box at once.
static void test_setup_live_changes(void)
{
    enum { BOX_PIXELS = (33 * 15 + 2) * CELL_W * CELL_H, SCREEN_PIXELS = 640 * 480 };   // + ▲ ▼
    start_terminal();
    input_keyboard_connected(true);
    uart_send("text \033[90mgray\033[m");
    open_setup();

    // Background, a card color: black -> navy -> dark green -> blue. The
    // cells under the box aren't drawn (it doesn't blink), the rest and the
    // margins are.
    for (int i = 0; i < ITEM_BACKGROUND; i++)
        press(KEY_DOWN);
    uint64_t before = card.pixels_drawn;
    press(KEY_RIGHT);
    CHECK(card.pixels_drawn - before <= SCREEN_PIXELS + BOX_PIXELS / 2);   // not screen + 2 boxes
    press(KEY_RIGHT);
    press(KEY_RIGHT);
    CHECK(count_in_cell(0, 10, 3) == CELL_W * CELL_H);   // card blue behind the box
    CHECK(fb_get_pixel(&card, 0, 0) == 3);                // the margins too

    // Gray (ANSI 8): sky blue -> green.
    press(KEY_DOWN);
    CHECK(count_in_cell(0, 5, 5) > 0);
    press(KEY_LEFT);
    CHECK(count_in_cell(0, 5, 4) > 0 && count_in_cell(0, 5, 5) == 0);

    // A setting that doesn't show (the bell) draws only the box.
    for (int i = ITEM_LIGHT_GRAY; i != ITEM_BELL; i = (i + ITEM_COUNT - 1) % ITEM_COUNT)
        press(KEY_UP);
    before = card.pixels_drawn;
    press(KEY_RIGHT);
    CHECK(card.pixels_drawn - before <= BOX_PIXELS);

    CHECK(strcmp(press(KEY_ENTER), "") == 0);   // no resize, no size report
    CHECK(terminal_settings()->bg == 3 && terminal_settings()->gray == 4);
    CHECK(count_in_cell(0, 10, 3) == CELL_W * CELL_H);
    CHECK(count_in_cell(0, 0, 15) > 0);         // default text: white
}

// Aspect ratio (tasks 14.3, 14.4): 16:9 offers the 16:9 resolutions; back
// to 4:3, a 16:9 resolution becomes the 4:3 one with the same rows. Both go
// to the output when the menu closes, and the menu shows the host's choice.
static void test_setup_aspect(void)
{
    start_terminal();
    input_keyboard_connected(true);
    open_setup();
    change_item(ITEM_RESOLUTION, KEY_LEFT, 1);    // 4:3: wraps to 320x240, skipping 16:9
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);
    for (int i = ITEM_RESOLUTION; i > ITEM_ASPECT; i--)
        press(KEY_UP);
    press(KEY_RIGHT);                             // Auto (4:3) -> 4:3
    press(KEY_RIGHT);                             // 16:9
    press(KEY_DOWN);
    press(KEY_RIGHT);                             // 320x240 -> 848x480
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);  // only when the menu closes
    CHECK(strcmp(press(KEY_ESCAPE), "\033[8;34;121t") == 0);
    CHECK(output_aspect() == OUTPUT_ASPECT_16_9);
    CHECK(card.width == 848 && card.height == 480);
    CHECK(terminal_settings()->aspect == OUTPUT_ASPECT_16_9);
    CHECK(info_mode() == 0x03);
    OutputAspect saved;   // for this monitor (the emulators' FTN 0001), task 14.5
    CHECK(config_monitor_aspect(&(MonitorId){ "FTN", 1 }, &saved) && saved == OUTPUT_ASPECT_16_9);

    // The host can't go back to 4:3 under a 16:9 terminal.
    uint8_t b[2];
    spi_send(b, fc_aspect_ratio(b, sizeof b, FC_ASPECT_4_3));
    CHECK(output_aspect() == OUTPUT_ASPECT_16_9);

    // The menu: 4:3 turns 848x480 into 640x480.
    open_setup();
    change_item(ITEM_ASPECT, KEY_LEFT, 1);
    CHECK(strcmp(press(KEY_ESCAPE), "\033[8;34;91t") == 0);
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3 && card.width == 640);
    CHECK(terminal_settings()->resolution == FB_RES_640X480);

    // The host's 16:9 shows in the menu; closing it saves that.
    spi_send(b, fc_aspect_ratio(b, sizeof b, FC_ASPECT_16_9));
    CHECK(terminal_settings()->aspect == OUTPUT_ASPECT_4_3);   // not saved by the host
    open_setup();
    CHECK(strcmp(press(KEY_ESCAPE), "") == 0);   // same size: no restart
    CHECK(terminal_settings()->aspect == OUTPUT_ASPECT_16_9);
    terminal_set_settings(&terminal_default_settings);
    CHECK(output_aspect() == OUTPUT_ASPECT_4_3);
}

// A new resolution or font size restarts the terminal: cleared screen, new
// size, size report (xterm's ESC [ 8 ; rows ; cols t).
static void test_setup_resize(void)
{
    start_terminal();
    input_keyboard_connected(true);
    uart_send("text");
    open_setup();
    change_item(ITEM_RESOLUTION, KEY_RIGHT, 1);   // 640x240
    CHECK(card.height == 480);                    // only when the menu closes
    CHECK(strcmp(press(KEY_ESCAPE), "\033[8;17;91t") == 0);
    CHECK(card.width == 640 && card.height == 240);
    CHECK(info_mode() == 0x01);                       // terminal, 640x240
    CHECK(count_in_cell(0, 0, 15) == 0);              // cleared: "t" gone
    CHECK(count_in_cell(0, 1, 0) == CELL_W * CELL_H);
    uart_send("\033[18t");
    CHECK(strcmp(uart_reply(), "\033[8;17;91t") == 0);

    // 320x240 with an 8x16 font: 40x15 cells, and the box still fits.
    open_setup();
    change_item(ITEM_RESOLUTION, KEY_RIGHT, 1);   // 320x240
    for (int i = 0; i < ITEM_RESOLUTION; i++)
        press(KEY_UP);
    change_item(0, KEY_RIGHT, 2);                 // vga 8x16
    CHECK(strcmp(press(KEY_ESCAPE), "\033[8;15;40t") == 0);
    CHECK(card.width == 320 && card.height == 240);
    open_setup();
    CHECK(reference_match(&card, "terminal_setup_320x240"));
    press(KEY_ESCAPE);

    // Same size, another font (vga -> ibm, both 8x16): redrawn, no restart.
    uart_send("same size");
    open_setup();
    change_item(ITEM_FONT, KEY_RIGHT, 1);
    CHECK(strcmp(press(KEY_ESCAPE), "") == 0);
    CHECK(terminal_settings()->font == 3);
    CHECK(count_in_cell(0, 0, 15) > 0);           // "s" still there

    // The mode switch to graphics and back keeps the settings.
    uint8_t b[8];
    spi_send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    spi_send(b, fc_mode_switch(b, sizeof b, FC_MODE_TERMINAL, FC_RESOLUTION_640X480));
    CHECK(card.width == 320 && strcmp(uart_reply(), "\033[8;15;40t") == 0);
}

// Insets leave cells empty around the terminal: applied when the menu
// closes, keeping the text that fits, with a size report.
static void test_setup_insets(void)
{
    start_terminal();
    input_keyboard_connected(true);
    uart_send("line one\r\nline two");
    open_setup();
    change_item(ITEM_INSET_ROWS, KEY_RIGHT, 1);
    press(KEY_DOWN);
    press(KEY_RIGHT);
    press(KEY_RIGHT);
    CHECK(terminal_settings()->inset_rows == 0);           // only when the menu closes
    CHECK(strcmp(press(KEY_ESCAPE), "\033[8;32;87t") == 0);
    CHECK(terminal_settings()->inset_rows == 1 && terminal_settings()->inset_cols == 2);
    CHECK(count_in_cell(0, 0, 15) == 0);                    // the inset: background
    CHECK(count_in_cell(1, 2, 15) > 0);                     // "l" of "line one", moved in
    CHECK(count_in_cell(2, 2, 15) > 0);                     // "line two" kept
    CHECK(count_in_cell(2, 10, LIME) == CELL_W * CELL_H);   // the cursor after it
    uart_send("\033[18t");
    CHECK(strcmp(uart_reply(), "\033[8;32;87t") == 0);

    // The last row and column are the ones before the insets.
    uart_send("\033[32;87Hz");
    CHECK(count_in_cell(32, 88, LIME) > 0);                 // the cursor stays on it
    CHECK(count_in_cell(33, 88, 15) == 0 && count_in_cell(32, 89, 15) == 0);

    // The menu stays centred on the screen; the list scrolls to the insets.
    uart_send("\033[15;40Hunder the box\033[H");
    open_setup();
    press(KEY_UP);   // wraps to the last item
    CHECK(reference_match(&card, "terminal_setup_insets"));
    press(KEY_ESCAPE);
    CHECK(count_in_cell(15, 41, 15) > 0);                   // the cells under it back

    // Back to none: the whole screen again.
    open_setup();
    change_item(ITEM_INSET_ROWS, KEY_LEFT, 1);
    press(KEY_DOWN);
    press(KEY_LEFT);
    press(KEY_LEFT);
    CHECK(strcmp(press(KEY_ESCAPE), "\033[8;34;91t") == 0);
    CHECK(count_in_cell(0, 1, 15) > 0);                     // "i" of "line" at the top again
}

static void test_setup_uart_speed(void)
{
    start_terminal();
    input_keyboard_connected(true);
    CHECK(comm_test_uart_baud() == 115200);
    open_setup();
    change_item(ITEM_UART, KEY_LEFT, 1);    // 57600
    CHECK(comm_test_uart_baud() == 115200);   // only when the menu closes
    CHECK(strcmp(press_with(KEY_LCTRL, KEY_F12), "") == 0);   // Ctrl+F12 closes too
    CHECK(comm_test_uart_baud() == 57600 && terminal_settings()->baud == 57600);
    open_setup();
    change_item(ITEM_UART, KEY_RIGHT, 5);   // past 921600: wraps to 9600
    press(KEY_ESCAPE);
    CHECK(comm_test_uart_baud() == 9600);
}

static void test_setup_cursor_and_bell(void)
{
    start_terminal();
    input_keyboard_connected(true);
    open_setup();
    change_item(ITEM_CURSOR, KEY_RIGHT, 1);   // underline
    press(KEY_DOWN);
    change_item(0, KEY_LEFT, 1);              // blink off
    press(KEY_DOWN);
    press(KEY_DOWN);
    press(KEY_DOWN);
    change_item(0, KEY_RIGHT, 1);             // bell audible
    press(KEY_ESCAPE);
    run_vsyncs(3 * BLINK_VSYNCS);             // steady: shown in every phase
    CHECK(count_in_cell(0, 0, LIME) > 0 && count_in_cell(0, 0, LIME) < CELL_W * CELL_H);
    run_vsyncs(BLINK_VSYNCS);
    CHECK(count_in_cell(0, 0, LIME) > 0);
    int bells = output_test_bell_count();
    uart_send("\a");
    CHECK(output_test_bell_count() == bells + 1);
    CHECK(fb_get_pixel(&card, 0, 0) == 0);    // no flash
}

// The keyboard layout applies at once, also to a dead key typed in the
// terminal: ABNT2's ´ key, then a, sends á in UTF-8.
static void test_setup_keyboard_layout(void)
{
    enum { ABNT2_C_CEDILLA = 0x33, ABNT2_ACUTE = 0x2F };
    start_terminal();
    input_keyboard_connected(true);
    open_setup();
    change_item(ITEM_KEYBOARD, KEY_RIGHT, 2);   // US -> US Intl -> ABNT2
    CHECK(terminal_settings()->layout == 2);
    CHECK(strcmp(press(KEY_ESCAPE), "") == 0);
    CHECK(strcmp(press(ABNT2_C_CEDILLA), "\u00e7") == 0);
    CHECK(strcmp(press(KEY_KP_PERIOD), ",") == 0);   // ABNT2's keypad decimal comma (Num Lock on)
    press(KEY_NUM_LOCK);
    CHECK(strcmp(press(KEY_KP_PERIOD), "\033[3~") == 0);   // Num Lock off: Delete
    press(KEY_NUM_LOCK);
    CHECK(strcmp(press(ABNT2_ACUTE), "") == 0);
    CHECK(strcmp(press(KEY_A), "\u00e1") == 0);
    CHECK(strcmp(press_with(KEY_LSHIFT, ABNT2_ACUTE), "") == 0);   // ` dead grave
    CHECK(strcmp(press(KEY_A), "\u00e0") == 0);

    open_setup();
    change_item(ITEM_KEYBOARD, KEY_LEFT, 3);    // wraps: ABNT2 -> US Intl -> US -> Portuguese
    press(KEY_ESCAPE);
    CHECK(terminal_settings()->layout == LAYOUT_COUNT - 1);
    terminal_set_settings(&terminal_default_settings);
    CHECK(strcmp(press(ABNT2_C_CEDILLA), ";") == 0);   // back to US
}

// "Monitor AUTO" shows the edge frame only while it is picked; it changes
// no setting.
static void test_setup_monitor_auto(void)
{
    start_terminal();
    input_keyboard_connected(true);
    open_setup();
    CHECK(!fb_edge_frame_shown(&card));
    TerminalSettings before = *terminal_settings();
    change_item(ITEM_MONITOR_AUTO, KEY_RIGHT, 1);
    CHECK(fb_edge_frame_shown(&card));
    press(KEY_LEFT);
    CHECK(fb_edge_frame_shown(&card));
    press(KEY_UP);
    CHECK(!fb_edge_frame_shown(&card));
    press(KEY_DOWN);
    CHECK(fb_edge_frame_shown(&card));
    press(KEY_DOWN);                         // wraps to the first item
    CHECK(!fb_edge_frame_shown(&card));
    press(KEY_UP);
    CHECK(strcmp(press(KEY_ESCAPE), "") == 0);
    CHECK(!fb_edge_frame_shown(&card));      // closing takes it away
    CHECK(memcmp(terminal_settings(), &before, sizeof before) == 0);
}

// Settings from outside the menu (saved ones included) are checked.
static void test_settings_checked(void)
{
    start_terminal();
    uart_reply();
    TerminalSettings s = terminal_default_settings;
    s.font = 6;                  // an empty built-in slot
    s.resolution = FB_RES_CUSTOM;
    s.baud = 12345;
    s.fg = 16;
    s.bold = TERMINAL_BOLD_BRIGHT;
    s.layout = LAYOUT_COUNT;
    terminal_set_settings(&s);
    const TerminalSettings *now = terminal_settings();
    CHECK(now->font == 0 && now->resolution == FB_RES_640X480 && now->baud == 115200);
    CHECK(now->fg == 15 && now->bold == TERMINAL_BOLD_BRIGHT && now->layout == 0);
    CHECK(strcmp(uart_reply(), "") == 0);
}

// Sends an echo and reads the event stream until it goes idle (the bytes
// sent while the echo command goes out count too: SPI is full duplex).
// Returns the type of the first event; 0x04 (echo) when the echo came first.
static uint8_t first_event_after_echo(void)
{
    uint8_t tx[64], rx[64];
    memset(tx, 0xFF, sizeof tx);
    CHECK(fc_echo(tx, sizeof tx, 0x5A) == 2);
    comm_test_transfer(tx, rx, 2);   // the card runs the echo after this
    comm_test_transfer(tx + 2, rx + 2, sizeof tx - 2);
    int start = 0;
    while (start < (int)sizeof rx && rx[start] == 0xFF)
        start++;
    int end = start;
    while (end < (int)sizeof rx && rx[end] != 0xFF)
        end++;
    CHECK(end - start >= 3 && rx[end - 3] == 0x04 && rx[end - 2] == 0x00 && rx[end - 1] == 0x5A);
    return start < (int)sizeof rx ? rx[start] : 0xFF;
}

static void test_graphics_commands_skipped(void)
{
    start_terminal();
    uart_send("hello");
    static uint8_t before[FB_MAX_STRIDE * FB_MAX_HEIGHT];
    memcpy(before, card.pixels, sizeof before);

    // Drawing commands, a stream among them, are read and skipped; the
    // info query that follows still answers.
    uint8_t b[64];
    spi_send(b, fc_clear(b, sizeof b, 9));
    spi_send(b, fc_text(b, sizeof b, 0, 0, 0, 9, 0, "XXXX", 4));
    spi_send(b, fc_rect(b, sizeof b, 0, 0, 100, 100, 9, true));
    CHECK(same_pixels(card.pixels, before));
    CHECK(info_mode() == 0x00);

    // So are pointer and mouse-motion settings: the pointer stays shown,
    // and motion events stay off once in graphics mode (checked below).
    spi_send(b, fc_pointer(b, sizeof b, false));
    CHECK(!atomic_load(&card.pointer.hidden));
    spi_send(b, fc_motion_events(b, sizeof b, 0, true));

    // Keys and the mouse go to the terminal, not to the event stream: the
    // echo is the first event.
    input_keyboard_connected(true);
    input_mouse_connected(true);
    hold(KEY_A, true);
    hold(KEY_A, false);
    mouse_buttons_now(1, 0);
    mouse_buttons_now(0, 0);
    CHECK(first_event_after_echo() == 0x04);

    // To graphics: the terminal stops, UART bytes are ignored.
    spi_send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_320X240));
    CHECK(info_mode() == 0x12);
    CHECK(!terminal_running());
    uart_send("ignored");
    spi_send(b, fc_clear(b, sizeof b, 9));
    CHECK(fb_get_pixel(&card, 0, 0) == 9);
    input_mouse_report(5, 5, 0, 0);
    CHECK(first_event_after_echo() == 0x04);   // motion events still off
    hold(KEY_A, true);
    CHECK(first_event_after_echo() == 0x00);   // keyboard
    hold(KEY_A, false);
    first_event_after_echo();
    input_keyboard_connected(false);
    spi_send(b, fc_pointer(b, sizeof b, false));
    CHECK(!fb_pointer_frame(&card).visible);

    // And back: a clear terminal at 640x480 with its size report. The
    // terminal shows the pointer the host hid, while a mouse is connected.
    uart_reply();
    spi_send(b, fc_mode_switch(b, sizeof b, FC_MODE_TERMINAL, FC_RESOLUTION_320X240));
    CHECK(info_mode() == 0x00);
    CHECK(fb_pointer_frame(&card).visible);
    input_mouse_connected(false);
    run_vsyncs(1);
    CHECK(!fb_pointer_frame(&card).visible);
    CHECK(card.width == 640 && card.height == 480);
    CHECK(strcmp(uart_reply(), "\033[8;34;91t") == 0);
    CHECK(count_in_cell(0, 0, LIME) == CELL_W * CELL_H);
    CHECK(count_in_cell(0, 1, 0) == CELL_W * CELL_H);
}

int main(void)
{
    test_start();
    test_size_query();
    test_text_and_colors();
    test_bold_and_italic_styles();
    test_damage_only();
    test_scroll();
    test_split_and_unknown_sequences();
    test_combining_characters();
    test_wide_characters();
    test_visual_bell();
    test_audible_bell();
    test_reverse_video();
    test_cursor();
    test_blinking_text();
    test_keys();
    test_key_repeat();
    test_key_restarts_blink();
    test_no_key_repeat_in_graphics();
    test_graphics_commands_skipped();
    test_mouse_reporting_off();
    test_mouse_x10_encoding();
    test_mouse_sgr_buttons_and_wheel();
    test_mouse_cells_and_margins();
    test_mouse_motion();
    test_drag_copies_and_middle_pastes();
    test_click_without_drag();
    test_double_and_triple_click();
    test_wrapped_line_copies_whole();
    test_bracketed_paste();
    test_shift_overrides_mouse_reporting();
    test_highlight_goes_when_text_changes();
    test_setup_menu_box();
    test_setup_live_changes();
    test_setup_resize();
    test_setup_aspect();
    test_setup_insets();
    test_setup_uart_speed();
    test_setup_cursor_and_bell();
    test_setup_keyboard_layout();
    test_setup_monitor_auto();
    test_settings_checked();
    fb_free(&card);
    return check_exit_code();
}
