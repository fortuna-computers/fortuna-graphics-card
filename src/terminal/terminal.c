// The terminal: libvterm's screen layer drawn into the framebuffer.
//
// Drawing follows libvterm's damage reports, merged until the end of each
// chunk of input (VTERM_DAMAGE_SCROLL): scrolls of whole lines move pixel
// rows, anything else redraws only the cells reported.
//
// The cursor moves on screen only at moments its place is settled: on the
// UART a sequence arrives a byte at a time, and moving the cursor after each
// byte would flash it at the places in between (the CR before an LF, a
// program redrawing a line). Those moments are: a program shows the cursor
// again (Neovim and tmux hide it while they update the screen, and show it
// when done), a VSync passes with no input, or, while input keeps coming with
// the cursor visible, every CURSOR_MAX_WAIT_VSYNCS. Meanwhile it stays drawn
// where it was, until libvterm redraws or moves that cell.
#include "terminal.h"

#include "cell.h"
#include "colors.h"
#include "fonts/fonts.h"
#include "fonts/utf8.h"
#include "keys.h"
#include "setup.h"
#include "comm/comm.h"
#include "output/output.h"

#include <vterm.h>

#include <stdio.h>
#include <string.h>

enum {
    BLINK_VSYNCS = 30,         // half a second at 60 Hz
    REPEAT_DELAY_VSYNCS = 30,  // key repeat starts after half a second
    REPEAT_VSYNCS = 2,         // then about 30 per second
    FLASH_VSYNCS = 6,          // visual bell: the screen inverted for 100 ms
    CURSOR_MAX_WAIT_VSYNCS = 3,  // the cursor follows a stream of input 20 times a second
};

typedef struct {
    Framebuffer *fb;
    TerminalWrite write;
    VTerm *vt;
    VTermScreen *screen;
    const Font *font;
    int rows, cols;
    int x0, y0;                // pixel position of cell (0, 0): the cells are centred

    VTermPos cursor;
    bool cursor_visible;       // the remote program's choice (DECTCEM)
    bool cursor_blink;
    int cursor_shape;          // VTERM_PROP_CURSORSHAPE_*
    bool cursor_drawn;         // the cursor is in the pixels now, at cursor_drawn_at
    VTermPos cursor_drawn_at;
    bool cursor_waiting;       // input arrived since the cursor was last placed
    bool cursor_turned_on;     // the current input chunk showed the cursor (DECTCEM)
    uint32_t wait_start;       // VSync count when the waiting began
    uint32_t input_vsync;      // VSync count when input last arrived

    bool blink_on;             // phase shared by the cursor and blinking text
    uint32_t blink_start;      // VSync count the phase is measured from
    bool blink_text_seen;      // some cell with the blink attribute was drawn

    // Key repeat (USB keyboards don't repeat): the last key pressed repeats
    // while it is held, until another key or a modifier goes down or it,
    // or a modifier, comes up.
    bool repeating;
    InputEvent repeat_key;     // the press, sent again as it was
    uint32_t repeat_at;        // VSync count of the next repeat

    // Visual bell: the whole buffer is inverted (every pixel XOR 15, the
    // DAC's RGB inverse) and cells drawn meanwhile are drawn inverted too, so
    // inverting again at the end restores the screen exactly.
    bool flashing;
    uint32_t flash_end;        // VSync count the flash ends at

    // Reverse video (DECSCNM, ESC [?5h): Neovim's visual bell sends it on and
    // off 100 ms apart. Shown the same way as the flash, by inverting the
    // pixels, instead of redrawing every cell twice (slow on the Pico).
    bool screen_reverse;
    bool drop_reverse_damage;  // the whole-screen damage libvterm queues for it

    // Setup menu: while open, libvterm still takes the UART's bytes but
    // nothing of the terminal is drawn (the box stays on top); closing it
    // redraws the screen. The menu edits a copy of the settings.
    bool menu_open;
    TerminalSettings menu_settings;
    int menu_row, menu_col;    // the box's top-left cell: cells under it aren't drawn
} Terminal;

const TerminalSettings terminal_default_settings = {
    .font = 0,
    .resolution = FB_RES_640X480,
    .baud = 115200,
    .cursor = TERMINAL_CURSOR_BLOCK,
    .cursor_blink = true,
    .bold = TERMINAL_BOLD_SHIFT,
    .italic = TERMINAL_ITALIC_THIRDS,
    .bell = TERMINAL_BELL_VISUAL,
    .fg = TERM_WHITE,
    .bg = TERM_BLACK,
    .gray = TERM_SKY_BLUE,
};

static Terminal term;
static TerminalSettings settings = terminal_default_settings;

// ---- drawing --------------------------------------------------------------

// ANSI color 0-15 to card color, gray as the settings say.
static uint8_t ansi_color(uint8_t idx, bool bright)
{
    if (bright && idx < 8)
        idx += 8;
    return colors_ansi(idx, settings.gray);
}

static uint8_t card_color(VTermColor color, bool bright)
{
    if (VTERM_COLOR_IS_DEFAULT_FG(&color))
        return settings.fg;
    if (VTERM_COLOR_IS_DEFAULT_BG(&color))
        return settings.bg;
    if (VTERM_COLOR_IS_INDEXED(&color) && color.indexed.idx < 16)
        return ansi_color(color.indexed.idx, bright);
    vterm_screen_convert_color_to_rgb(term.screen, &color);   // 256 colors, true color
    return colors_rgb(color.rgb.red, color.rgb.green, color.rgb.blue, settings.gray);
}

static bool cursor_shows(void)
{
    return term.cursor_visible && (term.blink_on || !term.cursor_blink);
}

// libvterm marks the right half of a wide character with chars[0] = -1.
static bool is_right_half(const VTermScreenCell *c)
{
    return c->chars[0] == (uint32_t)-1;
}

// The pixels are inverted (XOR 15) while exactly one of the visual bell's
// flash and reverse video is on: cells are then drawn inverted too.
static bool inverted(void)
{
    return term.flashing != term.screen_reverse;
}

static bool under_menu(int row, int col)
{
    return term.menu_open && row >= term.menu_row && row < term.menu_row + SETUP_ROWS
           && col >= term.menu_col && col < term.menu_col + SETUP_COLS;
}

static void draw_cell(int row, int col, bool with_cursor)
{
    if (under_menu(row, col))
        return;   // the box stays on top, drawn once
    VTermScreenCell c;
    if (!vterm_screen_get_cell(term.screen, (VTermPos){ .row = row, .col = col }, &c))
        return;
    // The right half keeps whatever pen its cell had before; the character's
    // own colors and attributes are in the left half.
    bool right_half = is_right_half(&c);
    if (right_half && col > 0)
        vterm_screen_get_cell(term.screen, (VTermPos){ .row = row, .col = col - 1 }, &c);
    if (term.screen_reverse)
        c.attrs.reverse = !c.attrs.reverse;   // libvterm flipped it; the pixels are inverted instead
    bool bright = c.attrs.bold && settings.bold == TERMINAL_BOLD_BRIGHT;
    CellLook look = {
        .fg = card_color(c.fg, bright),
        .bg = card_color(c.bg, false),
        .bold = c.attrs.bold && settings.bold != TERMINAL_BOLD_BRIGHT,
        .italic = c.attrs.italic,
        .underline = c.attrs.underline != 0,
        .strike = c.attrs.strike,
    };
    if (c.attrs.reverse) {
        uint8_t t = look.fg;
        look.fg = look.bg;
        look.bg = t;
    }
    if (c.attrs.blink) {
        term.blink_text_seen = true;
        if (!term.blink_on)
            look.fg = look.bg, look.underline = look.strike = false;
    }
    uint8_t cursor_color = TERM_LIME;
    bool block = with_cursor && term.cursor_shape == VTERM_PROP_CURSORSHAPE_BLOCK;
    if (block) {
        look.fg = look.bg;
        look.bg = cursor_color;
    }
    if (inverted()) {
        look.fg ^= 15;
        look.bg ^= 15;
        cursor_color ^= 15;
    }

    // Wide characters (emoji, CJK) are beyond the Latin fonts: both cells
    // show the replacement character, so the width stays visible.
    const uint8_t *glyph = nullptr;
    if (right_half || c.width == 2)
        glyph = font_glyph(term.font, UTF8_INVALID);
    else if (c.chars[0] != 0)
        glyph = font_glyph(term.font, c.chars[0]);
    int x = term.x0 + col * term.font->width;
    int y = term.y0 + row * term.font->height;
    cell_draw(term.fb, x, y, term.font, glyph, &look, settings.bold, settings.italic);

    if (with_cursor && term.cursor_shape == VTERM_PROP_CURSORSHAPE_UNDERLINE)
        cell_draw_underline(term.fb, x, y, term.font, cursor_color);
    else if (with_cursor && term.cursor_shape == VTERM_PROP_CURSORSHAPE_BAR_LEFT)
        cell_draw_bar(term.fb, x, y, term.font, cursor_color);
}

static void hide_cursor(void)
{
    if (term.cursor_drawn && !term.menu_open)
        draw_cell(term.cursor_drawn_at.row, term.cursor_drawn_at.col, false);
    term.cursor_drawn = false;
}

static void show_cursor(void)
{
    if (cursor_shows() && !term.menu_open && !term.cursor_waiting) {
        draw_cell(term.cursor.row, term.cursor.col, true);
        term.cursor_drawn = true;
        term.cursor_drawn_at = term.cursor;
    }
}

static bool rows_hold(int start_row, int end_row, VTermPos pos)
{
    return pos.row >= start_row && pos.row < end_row;
}

static void draw_rect(VTermRect r)
{
    for (int row = r.start_row; row < r.end_row; row++)
        for (int col = r.start_col; col < r.end_col; col++)
            draw_cell(row, col, false);
}

// The pixels around the cells, in the background color (it may have changed).
static void paint_margins(void)
{
    Framebuffer *fb = term.fb;
    uint8_t bg = settings.bg ^ (inverted() ? 15 : 0);
    int right = term.x0 + term.cols * term.font->width;
    int bottom = term.y0 + term.rows * term.font->height;
    fb_fill_rect(fb, 0, 0, (uint16_t)fb->width, (uint16_t)term.y0, bg);
    fb_fill_rect(fb, 0, (int16_t)bottom, (uint16_t)fb->width, (uint16_t)(fb->height - bottom), bg);
    fb_fill_rect(fb, 0, 0, (uint16_t)term.x0, (uint16_t)fb->height, bg);
    fb_fill_rect(fb, (int16_t)right, 0, (uint16_t)(fb->width - right), (uint16_t)fb->height, bg);
}

static void redraw_all(void)
{
    if (term.vt == nullptr)
        return;
    paint_margins();
    term.cursor_drawn = false;
    draw_rect((VTermRect){ .start_row = 0, .end_row = term.rows, .start_col = 0, .end_col = term.cols });
    show_cursor();
}

// ---- libvterm callbacks ---------------------------------------------------

static int on_damage(VTermRect rect, void *user)
{
    (void)user;
    if (term.drop_reverse_damage) {   // the pixels were inverted instead
        term.drop_reverse_damage = false;
        return 1;
    }
    draw_rect(rect);
    VTermPos at = term.cursor_drawn_at;
    if (rows_hold(rect.start_row, rect.end_row, at) && at.col >= rect.start_col && at.col < rect.end_col)
        term.cursor_drawn = false;   // drawn over
    return 1;
}

// Whole lines move as pixel rows (the usual scroll). Anything narrower is
// left to libvterm, which reports it as damage instead. Like fb_scroll,
// moved pixels don't count in the emulator's timing model.
static int on_moverect(VTermRect dest, VTermRect src, void *user)
{
    (void)user;
    if (term.menu_open || src.start_col != 0 || src.end_col != term.cols)
        return 0;   // reported as damage instead
    int h = term.font->height;
    Framebuffer *fb = term.fb;
    size_t bytes = (size_t)((src.end_row - src.start_row) * h) * (size_t)fb->stride;
    memmove(&fb->pixels[(term.y0 + dest.start_row * h) * fb->stride],
            &fb->pixels[(term.y0 + src.start_row * h) * fb->stride], bytes);
    // The cursor moved along with its row, or was overwritten: both places
    // are drawn from libvterm's cells (already final: libvterm reports moves
    // when it flushes).
    VTermPos at = term.cursor_drawn_at;
    bool in_src = rows_hold(src.start_row, src.end_row, at);
    if (term.cursor_drawn && (in_src || rows_hold(dest.start_row, dest.end_row, at))) {
        if (in_src)
            draw_cell(at.row + dest.start_row - src.start_row, at.col, false);
        draw_cell(at.row, at.col, false);
        term.cursor_drawn = false;
    }
    return 1;
}

static int on_movecursor(VTermPos pos, VTermPos oldpos, int visible, void *user)
{
    (void)oldpos;
    (void)visible;   // DECTCEM arrives as VTERM_PROP_CURSORVISIBLE too
    (void)user;
    term.cursor = pos;   // drawn there once the input chunk is done
    return 1;
}

static void invert_screen(void)
{
    Framebuffer *fb = term.fb;
    size_t bytes = (size_t)fb->stride * (size_t)fb->height;
    for (size_t i = 0; i < bytes; i++)
        fb->pixels[i] ^= 0xFF;   // both pixels of the byte
}

static void draw_menu(void);
static void place_cursor(void);

// libvterm has just queued a whole-screen damage for the change (nothing
// else is pending: terminal_receive flushed before the sequence). It is
// flushed and dropped here, and the pixels inverted instead.
static void set_screen_reverse(bool on)
{
    term.drop_reverse_damage = true;   // also when it was on already: nothing to redraw
    vterm_screen_flush_damage(term.screen);
    term.drop_reverse_damage = false;
    if (on == term.screen_reverse)
        return;
    term.screen_reverse = on;
    invert_screen();
    if (term.menu_open)
        draw_menu();   // the box stays as it was
}

static int on_settermprop(VTermProp prop, VTermValue *val, void *user)
{
    (void)user;
    switch (prop) {
    case VTERM_PROP_CURSORVISIBLE:
        if (val->boolean && !term.cursor_visible)
            term.cursor_turned_on = true;
        term.cursor_visible = val->boolean;
        break;
    case VTERM_PROP_CURSORBLINK:
        term.cursor_blink = val->boolean;
        break;
    case VTERM_PROP_CURSORSHAPE:
        term.cursor_shape = val->number;
        break;
    case VTERM_PROP_REVERSE:
        set_screen_reverse(val->boolean);
        break;
    default:
        break;   // title, icon name, mouse mode...: nothing to show
    }
    return 1;
}

// A bell during a flash makes it last longer, without a second inversion.
// No flash over the setup menu.
static void start_flash(void)
{
    if (term.menu_open)
        return;
    if (!term.flashing)
        invert_screen();
    term.flashing = true;
    term.flash_end = output_vsync_count() + FLASH_VSYNCS;
}

static void end_flash(bool now)
{
    if (!term.flashing || (!now && (int32_t)(output_vsync_count() - term.flash_end) < 0))
        return;
    invert_screen();
    term.flashing = false;
}

static int on_bell(void *user)
{
    (void)user;
    if (settings.bell == TERMINAL_BELL_AUDIBLE)
        output_bell();
    else
        start_flash();
    return 1;
}

static const VTermScreenCallbacks screen_callbacks = {
    .damage = on_damage,
    .moverect = on_moverect,
    .movecursor = on_movecursor,
    .settermprop = on_settermprop,
    .bell = on_bell,
};

static void send_size_report(void)
{
    char report[32];
    int n = snprintf(report, sizeof report, "\033[8;%d;%dt", term.rows, term.cols);
    term.write((const uint8_t *)report, (size_t)n);
}

// Sequences libvterm doesn't handle itself. Only the size query (xterm's
// window operation 18) is answered; the rest is ignored, never drawn.
static int on_csi(const char *leader, const long args[], int argcount, const char *intermed,
                  char command, void *user)
{
    (void)user;
    if (command == 't' && leader == nullptr && intermed == nullptr && argcount >= 1
        && CSI_ARG(args[0]) == 18) {
        send_size_report();
        return 1;
    }
    return 0;
}

static const VTermStateFallbacks fallbacks = { .csi = on_csi };

static void on_output(const char *s, size_t len, void *user)
{
    (void)user;
    term.write((const uint8_t *)s, len);
}

static const int vterm_cursor_shape[] = {
    [TERMINAL_CURSOR_BLOCK] = VTERM_PROP_CURSORSHAPE_BLOCK,
    [TERMINAL_CURSOR_UNDERLINE] = VTERM_PROP_CURSORSHAPE_UNDERLINE,
    [TERMINAL_CURSOR_BAR] = VTERM_PROP_CURSORSHAPE_BAR_LEFT,
};

// The settings' cursor, until the remote program asks for another.
static void use_cursor_settings(void)
{
    term.cursor_shape = vterm_cursor_shape[settings.cursor];
    term.cursor_blink = settings.cursor_blink;
}

// ---- interface --------------------------------------------------------------

bool terminal_running(void)
{
    return term.vt != nullptr;
}

void terminal_stop(void)
{
    if (term.vt != nullptr)
        vterm_free(term.vt);
    term = (Terminal){};
}

bool terminal_start(Framebuffer *fb, TerminalWrite write)
{
    terminal_stop();
    const Font *font = fonts_get(settings.font);
    if (fb == nullptr || write == nullptr || font == nullptr) {
        fprintf(stderr, "terminal: cannot start: no framebuffer, output or font %u\n", settings.font);
        return false;
    }
    if (!output_set_mode(settings.resolution, false)) {
        fprintf(stderr, "terminal: cannot start: resolution %d refused\n", (int)settings.resolution);
        return false;
    }
    fb_clear(fb, settings.bg);

    int rows = fb->height / font->height;
    int cols = fb->width / font->width;
    VTerm *vt = vterm_new(rows, cols);
    if (vt == nullptr) {
        fprintf(stderr, "terminal: cannot start: no memory for libvterm (%dx%d)\n", cols, rows);
        return false;
    }
    term = (Terminal){
        .fb = fb,
        .write = write,
        .vt = vt,
        .font = font,
        .rows = rows,
        .cols = cols,
        .x0 = (fb->width - cols * font->width) / 2,
        .y0 = (fb->height - rows * font->height) / 2,
        .cursor_visible = true,
    };
    vterm_set_utf8(vt, 1);
    vterm_output_set_callback(vt, on_output, nullptr);
    term.screen = vterm_obtain_screen(vt);
    vterm_screen_set_callbacks(term.screen, &screen_callbacks, nullptr);
    vterm_screen_set_unrecognised_fallbacks(term.screen, &fallbacks, nullptr);
    vterm_screen_set_damage_merge(term.screen, VTERM_DAMAGE_SCROLL);
    vterm_screen_enable_altscreen(term.screen, 1);
    vterm_screen_reset(term.screen, 1);   // sets xterm's cursor: a blinking block
    vterm_screen_flush_damage(term.screen);
    use_cursor_settings();

    term.blink_start = output_vsync_count();
    term.blink_on = true;
    show_cursor();
    printf("terminal: %dx%d cells, font %dx%d\n", cols, rows, font->width, font->height);
    send_size_report();
    return true;
}

// Whether data[i..n) starts ESC [ ? 5, or is cut short inside it.
static bool reverse_video_ahead(const uint8_t *data, size_t i, size_t n)
{
    static const char seq[] = "\033[?5";
    size_t len = n - i < sizeof seq - 1 ? n - i : sizeof seq - 1;
    return memcmp(&data[i], seq, len) == 0;
}

// Damage is drawn before each ESC [ ? 5 (DECSCNM), so the whole-screen
// damage reverse video queues holds nothing else (set_screen_reverse).
void terminal_receive(const uint8_t *data, size_t n)
{
    if (term.vt == nullptr || n == 0)
        return;
    term.cursor_turned_on = false;
    size_t start = 0;
    for (size_t i = 1; i < n; i++) {
        if (data[i] == 0x1B && reverse_video_ahead(data, i, n)) {
            vterm_input_write(term.vt, (const char *)&data[start], i - start);
            vterm_screen_flush_damage(term.screen);
            start = i;
        }
    }
    vterm_input_write(term.vt, (const char *)&data[start], n - start);
    vterm_screen_flush_damage(term.screen);
    uint32_t now = output_vsync_count();
    if (!term.cursor_waiting)
        term.wait_start = now;
    term.cursor_waiting = true;
    term.input_vsync = now;
    if (term.cursor_turned_on && term.cursor_visible)
        place_cursor();   // a program finished updating the screen
}

static void place_cursor(void)
{
    term.cursor_waiting = false;
    hide_cursor();
    show_cursor();
}

// Puts the cursor in its new place once a VSync has passed since the last
// input, or, while input keeps coming, once it has waited long enough and is
// visible (a hidden one means a program is in the middle of an update).
static void place_waiting_cursor(void)
{
    uint32_t now = output_vsync_count();
    if (!term.cursor_waiting)
        return;
    bool quiet = now != term.input_vsync;
    bool waited = now - term.wait_start >= CURSOR_MAX_WAIT_VSYNCS && term.cursor_visible;
    if (quiet || waited)
        place_cursor();
}

// Pointer pixels to the cell under them; the margins around the cells
// count as the nearest cell.
static int clamp(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

// Our button numbers to xterm's (libvterm's): 1 left, 2 middle, 3 right,
// 4 and 5 the wheel.
static const int xterm_button[] = {
    [INPUT_BUTTON_LEFT] = 1,
    [INPUT_BUTTON_RIGHT] = 3,
    [INPUT_BUTTON_MIDDLE] = 2,
    [INPUT_BUTTON_WHEEL_UP] = 4,
    [INPUT_BUTTON_WHEEL_DOWN] = 5,
};

// libvterm keeps the mouse's cell and the buttons held, sends nothing while
// reporting is off, and skips moves within the same cell. A button acts at
// the last cell moved to, so the move comes first.
static void send_mouse(const InputEvent *ev)
{
    int row = clamp((ev->y - term.y0) / term.font->height, 0, term.rows - 1);
    int col = clamp((ev->x - term.x0) / term.font->width, 0, term.cols - 1);
    VTermModifier mod = keys_modifiers(ev->modifiers);
    vterm_mouse_move(term.vt, row, col, mod);
    if (ev->type == INPUT_MOUSE_BUTTON && ev->button < sizeof xterm_button / sizeof xterm_button[0])
        vterm_mouse_button(term.vt, xterm_button[ev->button], ev->pressed, mod);
}

// ---- settings ----------------------------------------------------------------

// Fields out of range get their default, logged.
static TerminalSettings checked(const TerminalSettings *in)
{
    const TerminalSettings *d = &terminal_default_settings;
    TerminalSettings s = *in;
#define CHECK_FIELD(cond, field)                                                        \
    if (!(cond)) {                                                                      \
        fprintf(stderr, "terminal: setting " #field " out of range (%ld), default used\n", \
                (long)s.field);                                                         \
        s.field = d->field;                                                             \
    }
    CHECK_FIELD(setup_font_ok(s.font), font)
    CHECK_FIELD(s.resolution >= 0 && s.resolution < FB_RES_COUNT
                && output_resolutions() & (1u << s.resolution), resolution)
    CHECK_FIELD(setup_baud_ok(s.baud), baud)
    CHECK_FIELD(s.cursor <= TERMINAL_CURSOR_BAR, cursor)
    CHECK_FIELD(s.bold <= TERMINAL_BOLD_SHIFT_DOWN, bold)
    CHECK_FIELD(s.italic <= TERMINAL_ITALIC_THIRDS, italic)
    CHECK_FIELD(s.bell <= TERMINAL_BELL_AUDIBLE, bell)
    CHECK_FIELD(s.fg < 16, fg)
    CHECK_FIELD(s.bg < 16, bg)
    CHECK_FIELD(s.gray < 16, gray)
#undef CHECK_FIELD
    return s;
}

const TerminalSettings *terminal_settings(void)
{
    return &settings;
}

// Takes settings that keep the terminal's size. Only what shows is redrawn:
// the cells for a new look, the cursor for a new cursor, nothing for the
// bell or the UART speed.
static void use_in_place(const TerminalSettings *s)
{
    bool new_cursor = s->cursor != settings.cursor || s->cursor_blink != settings.cursor_blink;
    bool new_look = s->font != settings.font || s->fg != settings.fg || s->bg != settings.bg
                    || s->gray != settings.gray || s->bold != settings.bold
                    || s->italic != settings.italic;
    if (term.vt == nullptr) {
        settings = *s;
        return;
    }
    hide_cursor();
    settings = *s;
    if (new_cursor)
        use_cursor_settings();
    term.font = fonts_get(settings.font);   // maybe another font of the same size
    if (new_look)
        redraw_all();
    else
        show_cursor();
}

void terminal_set_settings(const TerminalSettings *in)
{
    TerminalSettings s = checked(in);
    TerminalSettings old = settings;
    if (s.baud != old.baud && !comm_uart_set_baud(s.baud)) {
        fprintf(stderr, "terminal: UART speed %lu refused, keeping %lu\n", (unsigned long)s.baud,
                (unsigned long)old.baud);
        s.baud = old.baud;
    }
    const Font *now = fonts_get(old.font), *next = fonts_get(s.font);
    bool resize = s.resolution != old.resolution || now->width != next->width
                  || now->height != next->height;
    if (term.vt == nullptr || !resize) {
        use_in_place(&s);
        return;
    }
    // A new size: libvterm starts over on a cleared screen and the remote
    // side gets a size report (doc/modules/terminal.md § Resize).
    Framebuffer *fb = term.fb;
    TerminalWrite write = term.write;
    settings = s;
    if (terminal_start(fb, write))
        return;
    fprintf(stderr, "terminal: new font or resolution failed, back to the old ones\n");
    settings.font = old.font;
    settings.resolution = old.resolution;
    terminal_start(fb, write);
}

// ---- setup menu ---------------------------------------------------------------

enum { KEY_F12 = 0x45 };

static bool is_menu_key(const InputEvent *ev)
{
    return ev->type == INPUT_KEY && ev->pressed && ev->hid == KEY_F12
           && (ev->modifiers & INPUT_MOD_CTRL);
}

static void draw_menu(void)
{
    setup_draw(term.fb, term.font, term.x0 + term.menu_col * term.font->width,
               term.y0 + term.menu_row * term.font->height, &term.menu_settings);
}

static void open_menu(void)
{
    end_flash(true);
    hide_cursor();
    term.repeating = false;
    term.menu_open = true;
    term.menu_settings = settings;
    term.menu_row = (term.rows - SETUP_ROWS) / 2;
    term.menu_col = (term.cols - SETUP_COLS) / 2;
    setup_open();
    draw_menu();
}

// Font, resolution and UART speed wait for the menu to close (they restart
// the terminal or cut the line); the rest shows behind the box at once.
static void menu_changed(void)
{
    TerminalSettings live = term.menu_settings;
    live.font = settings.font;
    live.resolution = settings.resolution;
    live.baud = settings.baud;
    use_in_place(&live);
}

static void close_menu(void)
{
    VTerm *before = term.vt;
    term.menu_open = false;
    TerminalSettings chosen = term.menu_settings;
    terminal_set_settings(&chosen);   // a new size restarts the terminal
    if (term.vt != before)
        return;
    hide_cursor();
    draw_rect((VTermRect){ .start_row = term.menu_row, .end_row = term.menu_row + SETUP_ROWS,
                           .start_col = term.menu_col, .end_col = term.menu_col + SETUP_COLS });
    show_cursor();
}

static void menu_input(const InputEvent *ev)
{
    if (!ev->pressed)
        return;   // nothing to redraw
    switch (setup_key(ev, &term.menu_settings)) {
    case SETUP_CLOSED:
        close_menu();
        return;
    case SETUP_CHANGED:
        menu_changed();
        break;
    case SETUP_KEPT:
        break;
    }
    draw_menu();
}

void terminal_input(const InputEvent *ev)
{
    if (term.vt == nullptr)
        return;
    if (term.menu_open) {
        if (ev->type == INPUT_KEY)
            menu_input(ev);
        return;
    }
    if (is_menu_key(ev)) {
        open_menu();
        return;
    }
    if (ev->type != INPUT_KEY) {
        send_mouse(ev);
        return;
    }
    if (ev->type == INPUT_KEY && ev->pressed) {
        term.repeating = keys_repeats(ev->hid);   // a modifier pressed: no repeat of a stale character
        term.repeat_key = *ev;
        term.repeat_at = output_vsync_count() + REPEAT_DELAY_VSYNCS;
    } else if (ev->type == INPUT_KEY && (ev->hid == term.repeat_key.hid || !keys_repeats(ev->hid))) {
        term.repeating = false;
    }
    keys_press(term.vt, ev);
}

// A late loop sends one repeat and counts the next from now: no bursts.
static void send_repeat(void)
{
    uint32_t now = output_vsync_count();
    if (!term.repeating || (int32_t)(now - term.repeat_at) < 0)
        return;
    term.repeat_at = now + REPEAT_VSYNCS;
    keys_press(term.vt, &term.repeat_key);
}

// Redraws every blinking cell (only when one was drawn since the last pass
// found none).
static void redraw_blinking_text(void)
{
    if (!term.blink_text_seen)
        return;
    term.blink_text_seen = false;   // set again by draw_cell if one remains
    VTermScreenCell c;
    for (int row = 0; row < term.rows; row++)
        for (int col = 0; col < term.cols; col++)
            if (vterm_screen_get_cell(term.screen, (VTermPos){ .row = row, .col = col }, &c)
                && c.attrs.blink)
                draw_cell(row, col, false);
}

void terminal_poll(void)
{
    if (term.vt == nullptr)
        return;
    send_repeat();
    end_flash(false);
    if (term.menu_open)
        return;
    place_waiting_cursor();
    bool on = (output_vsync_count() - term.blink_start) / BLINK_VSYNCS % 2 == 0;
    if (on == term.blink_on)
        return;
    hide_cursor();
    term.blink_on = on;
    redraw_blinking_text();
    show_cursor();
}
