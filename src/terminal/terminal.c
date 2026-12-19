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
#include "monitor.h"
#include "selection.h"
#include "setup.h"
#include "comm/comm.h"
#include "config/config.h"
#include "framebuffer/corner_dots.h"
#include "output/aspect.h"
#include "output/output.h"

#include <vterm.h>

#include <stdio.h>
#include <string.h>

enum {
    BLINK_VSYNCS = 30,         // half a second at 60 Hz
    REPEAT_DELAY_VSYNCS = 30,  // key repeat starts after half a second
    REPEAT_VSYNCS = 2,         // then about 30 per second
    FLASH_VSYNCS = 6,          // visual bell: the screen inverted for 100 ms
    MULTI_CLICK_VSYNCS = 30,   // a second click within half a second: a double click
};

typedef struct {
    Framebuffer *fb;
    TerminalWrite write;
    VTerm *vt;
    VTermScreen *screen;
    const Font *font;
    int rows, cols;
    int x0, y0;                // pixel position of cell (0, 0): see grid_for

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

    // Copy and paste (task 9.12): the card's own use of the mouse, while the
    // remote program doesn't ask for mouse reports or Shift is held. Left
    // drag selects and copies, middle click pastes.
    int mouse_mode;            // VTERM_PROP_MOUSE_*: what the remote program asked for
    Selection selection;       // shown inverted
    bool selecting;            // the left button is held on a selection
    VTermPos drag_cell;        // the cell the drag last reached
    bool selection_stale;      // text under it changed: cleared after the input chunk
    uint8_t card_buttons;      // buttons whose press the card took, so their release too
    int clicks;                // 1, 2 or 3: the left clicks in a row on one cell
    VTermPos click_cell;
    uint32_t click_at;         // VSync count of the last left press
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
    .layout = 0,
    .inset_rows = 0,
    .inset_cols = 0,
    .aspect = OUTPUT_ASPECT_4_3,
    .aspect_auto = true,   // the monitor's shape: 4:3 without EDID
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
    if (selection_contains(&term.selection, row, col))
        c.attrs.reverse = !c.attrs.reverse;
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
        draw_cell(term.cursor.row, term.cursor.col, false);
    term.cursor_drawn = false;
}

static void show_cursor(void)
{
    if (cursor_shows() && !term.menu_open) {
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
    if (selection_touches(&term.selection, rect))
        term.selection_stale = true;
    draw_rect(rect);
    return 1;
}

// Whole lines move as pixel rows (the usual scroll). Anything narrower is
// left to libvterm, which reports it as damage instead; so is a move of the
// selection's cells, whose highlight would move along. Like fb_scroll,
// moved pixels don't count in the emulator's timing model.
static int on_moverect(VTermRect dest, VTermRect src, void *user)
{
    (void)user;
    if (selection_touches(&term.selection, src) || selection_touches(&term.selection, dest)) {
        term.selection_stale = true;
        return 0;
    }
    if (term.menu_open || src.start_col != 0 || src.end_col != term.cols)
        return 0;   // reported as damage instead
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

static void invert_screen(void)
{
    Framebuffer *fb = term.fb;
    size_t bytes = (size_t)fb->stride * (size_t)fb->height;
    for (size_t i = 0; i < bytes; i++)
        fb->pixels[i] ^= 0xFF;   // both pixels of the byte
}

static void draw_menu(void);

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
    case VTERM_PROP_MOUSE:
        term.mouse_mode = val->number;
        break;
    default:
        break;   // title, icon name...: nothing to show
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

// The terminal's cells: the screen's whole cells, centred, less the insets
// (left in the background color, like the pixels around the cells).
typedef struct {
    int rows, cols;
    int x0, y0;
} Grid;

static Grid grid_for(const Framebuffer *fb, const Font *font, const TerminalSettings *s)
{
    int rows = fb->height / font->height;
    int cols = fb->width / font->width;
    return (Grid){
        .rows = rows - 2 * s->inset_rows,
        .cols = cols - 2 * s->inset_cols,
        .x0 = (fb->width - cols * font->width) / 2 + s->inset_cols * font->width,
        .y0 = (fb->height - rows * font->height) / 2 + s->inset_rows * font->height,
    };
}

// New insets: libvterm keeps the text that still fits, the screen is drawn
// again on the new grid and the remote side gets a size report.
static void use_grid(void)
{
    Grid g = grid_for(term.fb, term.font, &settings);
    term.selection.shown = false;   // its cells may be gone
    term.selecting = false;
    term.rows = g.rows;
    term.cols = g.cols;
    term.x0 = g.x0;
    term.y0 = g.y0;
    vterm_set_size(term.vt, g.rows, g.cols);
    vterm_screen_flush_damage(term.screen);   // drawn over by redraw_all
    redraw_all();
    printf("terminal: %dx%d cells (insets %d rows, %d columns)\n", g.cols, g.rows,
           settings.inset_rows, settings.inset_cols);
    send_size_report();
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

// The saved settings (task 4), read when the terminal first starts. Nothing
// saved leaves the settings as they are (the defaults, unless set before).
static void load_settings(void)
{
    static bool loaded;
    if (loaded)
        return;
    loaded = true;
    TerminalSettings s = terminal_default_settings;
    config_load(&s);
    monitor_power_on_aspect(&s);
    terminal_set_settings(&s);
}

bool terminal_start(Framebuffer *fb, TerminalWrite write)
{
    load_settings();
    terminal_stop();
    const Font *font = fonts_get(settings.font);
    if (fb == nullptr || write == nullptr || font == nullptr) {
        fprintf(stderr, "terminal: cannot start: no framebuffer, output or font %u\n", settings.font);
        return false;
    }
    if (!(output_resolutions() & 1u << settings.resolution)) {
        // A 16:9 resolution saved, but the host set the monitor to 4:3 (0x02).
        FbResolution narrow = output_narrow_resolution(settings.resolution);
        fprintf(stderr, "terminal: resolution %d needs a 16:9 monitor, using %d\n",
                (int)settings.resolution, (int)narrow);
        settings.resolution = narrow;
    }
    if (!output_set_mode(settings.resolution, false)) {
        fprintf(stderr, "terminal: cannot start: resolution %d refused\n", (int)settings.resolution);
        return false;
    }
    fb_clear(fb, settings.bg);

    Grid g = grid_for(fb, font, &settings);
    int rows = g.rows, cols = g.cols;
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
        .x0 = g.x0,
        .y0 = g.y0,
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

static void unselect(void);

// Damage is drawn before each ESC [ ? 5 (DECSCNM), so the whole-screen
// damage reverse video queues holds nothing else (set_screen_reverse).
void terminal_receive(const uint8_t *data, size_t n)
{
    if (term.vt == nullptr || n == 0)
        return;
    hide_cursor();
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
    if (term.selection_stale)
        unselect();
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

static VTermPos cell_under(const InputEvent *ev)
{
    return (VTermPos){ .row = clamp((ev->y - term.y0) / term.font->height, 0, term.rows - 1),
                       .col = clamp((ev->x - term.x0) / term.font->width, 0, term.cols - 1) };
}

// libvterm keeps the mouse's cell and the buttons held, sends nothing while
// reporting is off, and skips moves within the same cell. A button acts at
// the last cell moved to, so the move comes first.
static void send_mouse(const InputEvent *ev)
{
    VTermPos at = cell_under(ev);
    VTermModifier mod = keys_modifiers(ev->modifiers);
    vterm_mouse_move(term.vt, at.row, at.col, mod);
    if (ev->type == INPUT_MOUSE_BUTTON && ev->button < sizeof xterm_button / sizeof xterm_button[0])
        vterm_mouse_button(term.vt, xterm_button[ev->button], ev->pressed, mod);
}

// ---- copy and paste (task 9.12) ------------------------------------------------

static bool same_cell(VTermPos a, VTermPos b)
{
    return a.row == b.row && a.col == b.col;
}

// Redraws the cells whose highlight differs between the old selection and
// the current one. The caller takes the cursor off first.
static void redraw_selection_change(const Selection *old)
{
    const Selection *now = &term.selection;
    int first = term.rows, last = -1;
    if (old->shown) {
        first = old->start.row;
        last = old->end.row;
    }
    if (now->shown) {
        first = now->start.row < first ? now->start.row : first;
        last = now->end.row > last ? now->end.row : last;
    }
    for (int row = first; row <= last; row++)
        for (int col = 0; col < term.cols; col++)
            if (selection_contains(old, row, col) != selection_contains(now, row, col))
                draw_cell(row, col, false);
}

// Takes the highlight off; the clipboard keeps what was copied.
static void unselect(void)
{
    Selection old = term.selection;
    term.selection.shown = false;
    term.selection_stale = false;
    redraw_selection_change(&old);
}

// A left press: 1, 2 or 3 clicks in a row on one cell select from the cell,
// by word or by line.
static void start_selection(VTermPos at)
{
    uint32_t now = output_vsync_count();
    bool again = same_cell(at, term.click_cell) && now - term.click_at <= MULTI_CLICK_VSYNCS;
    term.clicks = again ? term.clicks % 3 + 1 : 1;
    term.click_cell = at;
    term.click_at = now;
    static const SelectionUnit units[] = { SELECTION_CHARS, SELECTION_WORDS, SELECTION_LINES };
    Selection old = term.selection;
    selection_begin(&term.selection, term.vt, at, units[term.clicks - 1]);
    hide_cursor();
    redraw_selection_change(&old);
    show_cursor();
    term.selecting = true;
    term.drag_cell = at;
}

static void drag_selection(VTermPos to)
{
    if (same_cell(to, term.drag_cell))
        return;
    term.drag_cell = to;
    Selection old = term.selection;
    selection_extend(&term.selection, term.vt, to);
    hide_cursor();
    redraw_selection_change(&old);
    show_cursor();
}

// The left button comes up: what is selected goes to the clipboard.
static void end_selection(VTermPos at)
{
    drag_selection(at);
    term.selecting = false;
    selection_copy(&term.selection, term.vt);
}

// The clipboard goes to the remote computer as if typed, between
// bracketed-paste marks when the remote program asked for them (libvterm
// sends them only then).
static void paste(void)
{
    size_t len;
    const char *text = clipboard_text(&len);
    if (len == 0)
        return;
    vterm_keyboard_start_paste(term.vt);
    term.write((const uint8_t *)text, len);
    vterm_keyboard_end_paste(term.vt);
}

// The card takes the left and middle buttons while the remote program
// doesn't ask for mouse reports, or Shift is held (as in xterm); the rest
// goes to libvterm. A button the card took keeps its release too.
static void mouse_input(const InputEvent *ev)
{
    VTermPos at = cell_under(ev);
    if (ev->type == INPUT_MOUSE_MOTION) {
        if (term.selecting)
            drag_selection(at);
        else
            send_mouse(ev);
        return;
    }
    uint8_t bit = (uint8_t)(1u << ev->button);
    bool card_button = ev->button == INPUT_BUTTON_LEFT || ev->button == INPUT_BUTTON_MIDDLE;
    if (!ev->pressed && (term.card_buttons & bit)) {
        term.card_buttons &= (uint8_t)~bit;
        if (ev->button == INPUT_BUTTON_LEFT && term.selecting)
            end_selection(at);
        return;
    }
    bool card_takes = term.mouse_mode == VTERM_PROP_MOUSE_NONE || (ev->modifiers & INPUT_MOD_SHIFT);
    if (!ev->pressed || !card_button || !card_takes) {
        send_mouse(ev);
        return;
    }
    term.card_buttons |= bit;
    if (ev->button == INPUT_BUTTON_LEFT)
        start_selection(at);
    else
        paste();
}

// ---- settings ----------------------------------------------------------------

// Fields out of range get their default, logged.
static TerminalSettings checked(const TerminalSettings *in)
{
    const TerminalSettings *d = &terminal_default_settings;
    TerminalSettings s = *in;
    if (s.aspect_auto)
        s.aspect = monitor_auto_aspect();
#define CHECK_FIELD(cond, field)                                                        \
    if (!(cond)) {                                                                      \
        fprintf(stderr, "terminal: setting " #field " out of range (%ld), default used\n", \
                (long)s.field);                                                         \
        s.field = d->field;                                                             \
    }
    CHECK_FIELD(setup_font_ok(s.font), font)
    CHECK_FIELD(s.aspect == OUTPUT_ASPECT_4_3 || s.aspect == OUTPUT_ASPECT_16_9, aspect)
    CHECK_FIELD(s.resolution >= 0 && s.resolution < FB_RES_COUNT
                && output_aspect_resolutions(s.aspect) & (1u << s.resolution), resolution)
    CHECK_FIELD(setup_baud_ok(s.baud), baud)
    CHECK_FIELD(s.cursor <= TERMINAL_CURSOR_BAR, cursor)
    CHECK_FIELD(s.bold <= TERMINAL_BOLD_SHIFT_DOWN, bold)
    CHECK_FIELD(s.italic <= TERMINAL_ITALIC_THIRDS, italic)
    CHECK_FIELD(s.bell <= TERMINAL_BELL_AUDIBLE, bell)
    CHECK_FIELD(s.fg < 16, fg)
    CHECK_FIELD(s.bg < 16, bg)
    CHECK_FIELD(s.gray < 16, gray)
    CHECK_FIELD(s.layout < LAYOUT_COUNT, layout)
    CHECK_FIELD(s.inset_rows <= TERMINAL_INSET_ROWS_MAX, inset_rows)
    CHECK_FIELD(s.inset_cols <= TERMINAL_INSET_COLS_MAX, inset_cols)
#undef CHECK_FIELD
    return s;
}

const TerminalSettings *terminal_settings(void)
{
    return &settings;
}

OutputAspect terminal_auto_aspect(void)
{
    return monitor_auto_aspect();
}

// Takes settings that keep the screen's cells (font size, resolution). Only
// what shows is redrawn: the grid for new insets, the cells for a new look,
// the cursor for a new cursor, nothing for the bell or the UART speed.
static void use_in_place(const TerminalSettings *s)
{
    bool new_grid = s->inset_rows != settings.inset_rows || s->inset_cols != settings.inset_cols;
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
    if (new_grid)
        use_grid();
    else if (new_look)
        redraw_all();
    else
        show_cursor();
}

static void apply_settings(TerminalSettings s);

// The monitor shape is the output's, for the whole card. 16:9 goes first,
// since the new resolution may need it; 4:3 last, once the screen shows a
// 4:3 resolution (checked() pairs it with one). A refusal is logged by the
// output.
void terminal_set_settings(const TerminalSettings *in)
{
    TerminalSettings s = checked(in);
    if (s.aspect == OUTPUT_ASPECT_16_9 && output_aspect() != s.aspect)
        output_set_aspect(s.aspect);
    apply_settings(s);
    if (s.aspect == OUTPUT_ASPECT_4_3 && output_aspect() != s.aspect)
        output_set_aspect(s.aspect);
}

void terminal_save_settings(const TerminalSettings *in)
{
    terminal_set_settings(in);
    TerminalSettings stored = monitor_save_choice(&settings);   // the aspect ratio per monitor
    config_save(&stored);   // what took effect; written only if changed
}

static void apply_settings(TerminalSettings s)
{
    TerminalSettings old = settings;
    input_set_layout(layouts[s.layout]);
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
    fb_edge_frame_show(term.fb, setup_edge_frame_wanted());
}

static void open_menu(void)
{
    end_flash(true);
    hide_cursor();
    term.repeating = false;
    term.selecting = false;   // the highlight stays; the menu ignores the mouse
    term.card_buttons = 0;
    term.menu_open = true;
    term.menu_settings = settings;
    if (output_aspect() != settings.aspect) {      // the host changed it (0x02)
        term.menu_settings.aspect = output_aspect();
        term.menu_settings.aspect_auto = false;
    }
    // Centred on the screen's cells, insets or not: it may cover the insets.
    int screen_rows = term.fb->height / term.font->height;
    int screen_cols = term.fb->width / term.font->width;
    term.menu_row = (screen_rows - SETUP_ROWS) / 2 - settings.inset_rows;
    term.menu_col = (screen_cols - SETUP_COLS) / 2 - settings.inset_cols;
    setup_open();
    draw_menu();
}

// Font, resolution, aspect ratio, insets and UART speed wait for the menu to
// close (they resize the terminal, change the signal or cut the line); the
// rest shows behind the box at once.
static void menu_changed(void)
{
    TerminalSettings live = term.menu_settings;
    live.font = settings.font;
    live.resolution = settings.resolution;
    live.aspect = settings.aspect;
    live.inset_rows = settings.inset_rows;
    live.inset_cols = settings.inset_cols;
    live.baud = settings.baud;
    use_in_place(&live);
}

static void close_menu(void)
{
    VTerm *before = term.vt;
    int rows = term.rows, cols = term.cols;
    term.menu_open = false;
    fb_edge_frame_show(term.fb, false);
    TerminalSettings chosen = term.menu_settings;
    terminal_save_settings(&chosen);   // a new size restarts the terminal, new insets redraw it
    if (term.vt != before || term.rows != rows || term.cols != cols)
        return;
    hide_cursor();
    paint_margins();   // the box may have covered the insets
    draw_rect((VTermRect){ .start_row = clamp(term.menu_row, 0, term.rows),
                           .end_row = clamp(term.menu_row + SETUP_ROWS, 0, term.rows),
                           .start_col = clamp(term.menu_col, 0, term.cols),
                           .end_col = clamp(term.menu_col + SETUP_COLS, 0, term.cols) });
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

static void set_blink_phase(bool on)
{
    if (on == term.blink_on)
        return;
    hide_cursor();
    term.blink_on = on;
    redraw_blinking_text();
    show_cursor();
}

// Typing restarts the blink in its visible half, so the cursor never
// disappears just as a key goes down (as xterm does).
static void restart_blink(void)
{
    term.blink_start = output_vsync_count();
    set_blink_phase(true);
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
        mouse_input(ev);
        return;
    }
    if (ev->pressed && keys_repeats(ev->hid) && term.selection.shown) {
        hide_cursor();   // typing takes the highlight off (modifiers don't)
        unselect();
        show_cursor();
    }
    if (ev->pressed) {
        term.repeating = keys_repeats(ev->hid);   // a modifier pressed: no repeat of a stale character
        term.repeat_key = *ev;
        term.repeat_at = output_vsync_count() + REPEAT_DELAY_VSYNCS;
        restart_blink();
    } else if (ev->hid == term.repeat_key.hid || !keys_repeats(ev->hid)) {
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
    restart_blink();
    keys_press(term.vt, &term.repeat_key);
}

void terminal_poll(void)
{
    if (term.vt == nullptr)
        return;
    send_repeat();
    end_flash(false);
    if (term.menu_open)
        return;
    set_blink_phase((output_vsync_count() - term.blink_start) / BLINK_VSYNCS % 2 == 0);
}
