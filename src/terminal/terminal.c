// The terminal: libvterm's screen layer drawn into the framebuffer.
//
// Drawing follows libvterm's damage reports, merged until the end of each
// chunk of input (VTERM_DAMAGE_SCROLL): scrolls of whole lines move pixel
// rows, anything else redraws only the cells reported. The cursor is never
// in the pixels while libvterm works: it is taken off before a chunk of input
// and put back after, so moved rows never carry it along.
#include "terminal.h"

#include "cell.h"
#include "colors.h"
#include "fonts/fonts.h"
#include "fonts/utf8.h"
#include "keys.h"
#include "output/output.h"

#include <vterm.h>

#include <stdio.h>
#include <string.h>

enum {
    DEFAULT_FONT_SLOT = 0,     // fortuna 7x14
    BLINK_VSYNCS = 30,         // half a second at 60 Hz
    REPEAT_DELAY_VSYNCS = 30,  // key repeat starts after half a second
    REPEAT_VSYNCS = 2,         // then about 30 per second
    FLASH_VSYNCS = 6,          // visual bell: the screen inverted for 100 ms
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
    bool cursor_drawn;         // the cursor is in the pixels now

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
} Terminal;

static Terminal term;
static TerminalBold bold_style = TERMINAL_BOLD_SHIFT;
static TerminalItalic italic_style = TERMINAL_ITALIC_THIRDS;
static TerminalBell bell_style = TERMINAL_BELL_VISUAL;

// ---- drawing --------------------------------------------------------------

static uint8_t card_color(VTermColor color, bool bright)
{
    if (VTERM_COLOR_IS_DEFAULT_FG(&color))
        return TERM_DEFAULT_FG;
    if (VTERM_COLOR_IS_DEFAULT_BG(&color))
        return TERM_DEFAULT_BG;
    if (VTERM_COLOR_IS_INDEXED(&color) && color.indexed.idx < 16) {
        uint8_t idx = color.indexed.idx;
        return colors_ansi(bright && idx < 8 ? (uint8_t)(idx + 8) : idx);
    }
    vterm_screen_convert_color_to_rgb(term.screen, &color);   // 256 colors, true color
    return colors_rgb(color.rgb.red, color.rgb.green, color.rgb.blue);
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

static void draw_cell(int row, int col, bool with_cursor)
{
    VTermScreenCell c;
    if (!vterm_screen_get_cell(term.screen, (VTermPos){ .row = row, .col = col }, &c))
        return;
    // The right half keeps whatever pen its cell had before; the character's
    // own colors and attributes are in the left half.
    bool right_half = is_right_half(&c);
    if (right_half && col > 0)
        vterm_screen_get_cell(term.screen, (VTermPos){ .row = row, .col = col - 1 }, &c);
    bool bright = c.attrs.bold && bold_style == TERMINAL_BOLD_BRIGHT;
    CellLook look = {
        .fg = card_color(c.fg, bright),
        .bg = card_color(c.bg, false),
        .bold = c.attrs.bold && bold_style != TERMINAL_BOLD_BRIGHT,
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
    if (term.flashing) {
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
    cell_draw(term.fb, x, y, term.font, glyph, &look, bold_style, italic_style);

    if (with_cursor && term.cursor_shape == VTERM_PROP_CURSORSHAPE_UNDERLINE)
        cell_draw_underline(term.fb, x, y, term.font, cursor_color);
    else if (with_cursor && term.cursor_shape == VTERM_PROP_CURSORSHAPE_BAR_LEFT)
        cell_draw_bar(term.fb, x, y, term.font, cursor_color);
}

static void hide_cursor(void)
{
    if (term.cursor_drawn)
        draw_cell(term.cursor.row, term.cursor.col, false);
    term.cursor_drawn = false;
}

static void show_cursor(void)
{
    if (cursor_shows()) {
        draw_cell(term.cursor.row, term.cursor.col, true);
        term.cursor_drawn = true;
    }
}

static void draw_rect(VTermRect r)
{
    for (int row = r.start_row; row < r.end_row; row++)
        for (int col = r.start_col; col < r.end_col; col++)
            draw_cell(row, col, false);
}

// ---- libvterm callbacks ---------------------------------------------------

static int on_damage(VTermRect rect, void *user)
{
    (void)user;
    draw_rect(rect);
    return 1;
}

// Whole lines move as pixel rows (the usual scroll). Anything narrower is
// left to libvterm, which reports it as damage instead. Like fb_scroll,
// moved pixels don't count in the emulator's timing model.
static int on_moverect(VTermRect dest, VTermRect src, void *user)
{
    (void)user;
    if (src.start_col != 0 || src.end_col != term.cols)
        return 0;
    int h = term.font->height;
    Framebuffer *fb = term.fb;
    size_t bytes = (size_t)((src.end_row - src.start_row) * h) * (size_t)fb->stride;
    memmove(&fb->pixels[(term.y0 + dest.start_row * h) * fb->stride],
            &fb->pixels[(term.y0 + src.start_row * h) * fb->stride], bytes);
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

static int on_settermprop(VTermProp prop, VTermValue *val, void *user)
{
    (void)user;
    switch (prop) {
    case VTERM_PROP_CURSORVISIBLE:
        term.cursor_visible = val->boolean;
        break;
    case VTERM_PROP_CURSORBLINK:
        term.cursor_blink = val->boolean;
        break;
    case VTERM_PROP_CURSORSHAPE:
        term.cursor_shape = val->number;
        break;
    default:
        break;   // title, icon name, mouse mode...: nothing to show
    }
    return 1;
}

static void invert_screen(void)
{
    Framebuffer *fb = term.fb;
    size_t bytes = (size_t)fb->stride * (size_t)fb->height;
    for (size_t i = 0; i < bytes; i++)
        fb->pixels[i] ^= 0xFF;   // both pixels of the byte
}

// A bell during a flash makes it last longer, without a second inversion.
static void start_flash(void)
{
    if (!term.flashing)
        invert_screen();
    term.flashing = true;
    term.flash_end = output_vsync_count() + FLASH_VSYNCS;
}

static void end_flash(void)
{
    if (!term.flashing || (int32_t)(output_vsync_count() - term.flash_end) < 0)
        return;
    invert_screen();
    term.flashing = false;
}

static int on_bell(void *user)
{
    (void)user;
    if (bell_style == TERMINAL_BELL_AUDIBLE)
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
    const Font *font = fonts_get(DEFAULT_FONT_SLOT);
    if (fb == nullptr || write == nullptr || font == nullptr) {
        fprintf(stderr, "terminal: cannot start: no framebuffer, output or font\n");
        return false;
    }
    if (!output_set_mode(FB_RES_640X480, false)) {
        fprintf(stderr, "terminal: cannot start: 640x480 refused\n");
        return false;
    }
    fb_clear(fb, TERM_DEFAULT_BG);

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
        .cursor_blink = true,
        .cursor_shape = VTERM_PROP_CURSORSHAPE_BLOCK,
    };
    vterm_set_utf8(vt, 1);
    vterm_output_set_callback(vt, on_output, nullptr);
    term.screen = vterm_obtain_screen(vt);
    vterm_screen_set_callbacks(term.screen, &screen_callbacks, nullptr);
    vterm_screen_set_unrecognised_fallbacks(term.screen, &fallbacks, nullptr);
    vterm_screen_set_damage_merge(term.screen, VTERM_DAMAGE_SCROLL);
    vterm_screen_enable_altscreen(term.screen, 1);
    vterm_screen_reset(term.screen, 1);
    vterm_screen_flush_damage(term.screen);

    term.blink_start = output_vsync_count();
    term.blink_on = true;
    show_cursor();
    printf("terminal: %dx%d cells, font %dx%d\n", cols, rows, font->width, font->height);
    send_size_report();
    return true;
}

void terminal_receive(const uint8_t *data, size_t n)
{
    if (term.vt == nullptr || n == 0)
        return;
    hide_cursor();
    vterm_input_write(term.vt, (const char *)data, n);
    vterm_screen_flush_damage(term.screen);
    show_cursor();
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

void terminal_input(const InputEvent *ev)
{
    if (term.vt == nullptr)
        return;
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
    end_flash();
    bool on = (output_vsync_count() - term.blink_start) / BLINK_VSYNCS % 2 == 0;
    if (on == term.blink_on)
        return;
    hide_cursor();
    term.blink_on = on;
    redraw_blinking_text();
    show_cursor();
}

static void redraw_all(void)
{
    if (term.vt == nullptr)
        return;
    term.cursor_drawn = false;
    draw_rect((VTermRect){ .start_row = 0, .end_row = term.rows, .start_col = 0, .end_col = term.cols });
    show_cursor();
}

void terminal_set_bold(TerminalBold style)
{
    bold_style = style;
    redraw_all();
}

void terminal_set_italic(TerminalItalic style)
{
    italic_style = style;
    redraw_all();
}

void terminal_set_bell(TerminalBell style)
{
    bell_style = style;
}
