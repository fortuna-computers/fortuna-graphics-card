#include "setup.h"

#include "fonts/fonts.h"
#include "output/output.h"

#include <stdio.h>
#include <string.h>

enum {
    BOX_COLS = 33,
    LABEL_COLS = 13,
    VALUE_COLS = 14,
    BOX_FG = 15,         // white
    BOX_BG = 1,          // navy blue
    PICKED_FG = 1,
    PICKED_BG = 15,

    KEY_ENTER = 0x28,
    KEY_ESCAPE = 0x29,
    KEY_F12 = 0x45,
    KEY_RIGHT = 0x4F,
    KEY_LEFT = 0x50,
    KEY_DOWN = 0x51,
    KEY_UP = 0x52,
    KEY_KP_ENTER = 0x58,
};

static const uint32_t speeds[] = { 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600 };

static const char *const font_names[FONT_BUILTIN_SLOTS] = { "fortuna", "toshiba", "vga", "ibm" };

static const char *const resolution_names[FB_RES_COUNT] = { "640x480", "640x240", "320x240" };

static const char *const ansi_names[16] = {
    "black", "red", "green", "yellow", "blue", "magenta", "cyan", "light gray",
    "dark gray", "bright red", "bright green", "bright yellow", "bright blue",
    "bright magenta", "bright cyan", "bright white",
};

// The palette's names (framebuffer palette.c).
static const char *const card_names[16] = {
    "black", "navy blue", "dark green", "blue", "green", "sky blue", "lime", "cyan",
    "red", "magenta", "dark orange", "violet", "orange", "pink", "yellow", "white",
};

static const char *const cursor_names[] = { "block", "underline", "bar" };
static const char *const blink_names[] = { "off", "on" };
static const char *const bold_names[] = { "bright", "shift", "shift+down" };
static const char *const italic_names[] = { "off", "halves", "thirds" };
static const char *const bell_names[] = { "visual", "audible" };

bool setup_font_ok(uint8_t slot)
{
    return slot < FONT_BUILTIN_SLOTS && fonts_get(slot) != nullptr && font_names[slot] != nullptr;
}

bool setup_baud_ok(uint32_t baud)
{
    for (size_t i = 0; i < sizeof speeds / sizeof speeds[0]; i++)
        if (speeds[i] == baud)
            return true;
    return false;
}

static int baud_index(uint32_t baud)
{
    for (int i = 0; i < (int)(sizeof speeds / sizeof speeds[0]); i++)
        if (speeds[i] == baud)
            return i;
    return 0;
}

// ---- items ------------------------------------------------------------------
//
// Each item reads and writes one field as an index 0..count-1; name gives
// the text for an index, or null for one this card doesn't offer (an empty
// font slot, a resolution the output can't show), which Left/Right skip.

typedef struct {
    const char *label;
    int count;
    int (*get)(const TerminalSettings *s);
    void (*set)(TerminalSettings *s, int index);
    const char *(*name)(int index, char *buf, size_t size);
} Item;

static const char *font_name(int i, char *buf, size_t size)
{
    if (!setup_font_ok((uint8_t)i))
        return nullptr;
    const Font *f = fonts_get((uint16_t)i);
    snprintf(buf, size, "%s %dx%d", font_names[i], f->width, f->height);
    return buf;
}

static const char *resolution_name(int i, char *buf, size_t size)
{
    (void)buf, (void)size;
    return output_resolutions() & (1u << i) ? resolution_names[i] : nullptr;
}

static const char *baud_name(int i, char *buf, size_t size)
{
    snprintf(buf, size, "%lu", (unsigned long)speeds[i]);
    return buf;
}

#define NAMES(fn, table)                                                \
    static const char *fn(int i, char *buf, size_t size)                \
    {                                                                   \
        (void)buf, (void)size;                                          \
        return table[i];                                                \
    }
NAMES(cursor_name, cursor_names)
NAMES(blink_name, blink_names)
NAMES(bold_name, bold_names)
NAMES(italic_name, italic_names)
NAMES(bell_name, bell_names)
NAMES(ansi_name, ansi_names)
NAMES(card_name, card_names)

#define FIELD(getter, setter, field, type)                                     \
    static int getter(const TerminalSettings *s) { return (int)s->field; }     \
    static void setter(TerminalSettings *s, int i) { s->field = (type)i; }
FIELD(get_font, set_font, font, uint8_t)
FIELD(get_resolution, set_resolution, resolution, FbResolution)
FIELD(get_cursor, set_cursor, cursor, TerminalCursor)
FIELD(get_blink, set_blink, cursor_blink, bool)
FIELD(get_bold, set_bold, bold, TerminalBold)
FIELD(get_italic, set_italic, italic, TerminalItalic)
FIELD(get_bell, set_bell, bell, TerminalBell)
FIELD(get_fg, set_fg, fg, uint8_t)
FIELD(get_bg, set_bg, bg, uint8_t)
FIELD(get_light_gray, set_light_gray, light_gray, uint8_t)

static int get_baud(const TerminalSettings *s)
{
    return baud_index(s->baud);
}

static void set_baud(TerminalSettings *s, int i)
{
    s->baud = speeds[i];
}

static const Item items[] = {
    { "Font", FONT_BUILTIN_SLOTS, get_font, set_font, font_name },
    { "Resolution", FB_RES_COUNT, get_resolution, set_resolution, resolution_name },
    { "UART speed", sizeof speeds / sizeof speeds[0], get_baud, set_baud, baud_name },
    { "Cursor shape", 3, get_cursor, set_cursor, cursor_name },
    { "Cursor blink", 2, get_blink, set_blink, blink_name },
    { "Bold", 3, get_bold, set_bold, bold_name },
    { "Italic", 3, get_italic, set_italic, italic_name },
    { "Bell", 2, get_bell, set_bell, bell_name },
    { "Text color", 16, get_fg, set_fg, ansi_name },
    { "Background", 16, get_bg, set_bg, ansi_name },
    { "Light gray as", 16, get_light_gray, set_light_gray, card_name },
};

enum { ITEM_COUNT = sizeof items / sizeof items[0] };

static int picked;

void setup_open(void)
{
    picked = 0;
}

// The next value the card offers, wrapping around; the same one if no other.
static bool step(const Item *item, TerminalSettings *s, int dir)
{
    char buf[24];
    int now = item->get(s);
    for (int i = 1; i < item->count; i++) {
        int next = ((now + dir * i) % item->count + item->count) % item->count;
        if (item->name(next, buf, sizeof buf) != nullptr) {
            item->set(s, next);
            return true;
        }
    }
    return false;
}

SetupResult setup_key(const InputEvent *ev, TerminalSettings *settings)
{
    if (ev->type != INPUT_KEY || !ev->pressed)
        return SETUP_KEPT;
    switch (ev->hid) {
    case KEY_UP:
        picked = (picked + ITEM_COUNT - 1) % ITEM_COUNT;
        return SETUP_KEPT;
    case KEY_DOWN:
        picked = (picked + 1) % ITEM_COUNT;
        return SETUP_KEPT;
    case KEY_LEFT:
    case KEY_RIGHT:
        return step(&items[picked], settings, ev->hid == KEY_RIGHT ? 1 : -1) ? SETUP_CHANGED
                                                                              : SETUP_KEPT;
    case KEY_ESCAPE:
    case KEY_ENTER:
    case KEY_KP_ENTER:
    case KEY_F12:
        return SETUP_CLOSED;
    default:
        return SETUP_KEPT;
    }
}

// ---- drawing ----------------------------------------------------------------

typedef struct {
    Framebuffer *fb;
    const Font *font;
    int x, y;   // top-left pixel of the box
} Box;

static void put_row(const Box *box, int row, const char *utf8, uint8_t fg, uint8_t bg)
{
    font_draw_text(box->fb, (int16_t)box->x, (int16_t)(box->y + row * box->font->height),
                   box->font, fg, bg, utf8, strlen(utf8));
}

// A row of the box: left border, inner text padded to the width, right
// border. inner is ASCII, so its length is its width.
static void put_inner(const Box *box, int row, const char *inner, uint8_t fg, uint8_t bg)
{
    int w = box->font->width;
    put_row(box, row, "│", BOX_FG, BOX_BG);
    char padded[BOX_COLS];
    snprintf(padded, sizeof padded, "%-*s", BOX_COLS - 2, inner);
    font_draw_text(box->fb, (int16_t)(box->x + w), (int16_t)(box->y + row * box->font->height),
                   box->font, fg, bg, padded, strlen(padded));
    font_draw_text(box->fb, (int16_t)(box->x + (BOX_COLS - 1) * w),
                   (int16_t)(box->y + row * box->font->height), box->font, BOX_FG, BOX_BG, "│",
                   strlen("│"));
}

// A horizontal border: corners, lines, and a title in the middle (or none).
static void put_border(const Box *box, int row, const char *left, const char *right,
                       const char *title)
{
    char line[BOX_COLS * 3 + 1] = "";
    int title_len = (int)strlen(title);
    int before = (BOX_COLS - 2 - title_len) / 2;
    strcat(line, left);
    for (int i = 0; i < BOX_COLS - 2; i++) {
        if (i == before && title_len > 0) {
            strcat(line, title);
            i += title_len - 1;
        } else {
            strcat(line, "─");
        }
    }
    strcat(line, right);
    put_row(box, row, line, BOX_FG, BOX_BG);
}

void setup_draw(Framebuffer *fb, const Font *font, const TerminalSettings *settings)
{
    enum { ROWS = ITEM_COUNT + 4 };   // borders, a blank row and the help row
    Box box = {
        .fb = fb,
        .font = font,
        .x = (fb->width - BOX_COLS * font->width) / 2,
        .y = (fb->height - ROWS * font->height) / 2,
    };
    put_border(&box, 0, "┌", "┐", " Fortuna setup ");
    for (int i = 0; i < ITEM_COUNT; i++) {
        char buf[24], inner[BOX_COLS + 8];
        const char *value = items[i].name(items[i].get(settings), buf, sizeof buf);
        if (value == nullptr)
            value = "?";   // terminal_set_settings keeps this from happening
        int pad = VALUE_COLS - (int)strlen(value);
        snprintf(inner, sizeof inner, " %-*s <%*s%s%*s>", LABEL_COLS, items[i].label,
                 (pad + 1) / 2, "", value, pad / 2, "");
        bool on = i == picked;
        put_inner(&box, 1 + i, inner, on ? PICKED_FG : BOX_FG, on ? PICKED_BG : BOX_BG);
    }
    put_inner(&box, ROWS - 3, "", BOX_FG, BOX_BG);
    // The help row has arrows (3 bytes each in UTF-8): padded by hand.
    put_row(&box, ROWS - 2, "│ ↕ choose  ↔ change  Esc done  │", BOX_FG, BOX_BG);
    put_border(&box, ROWS - 1, "└", "┘", "");
}
