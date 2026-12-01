#include "setup.h"

#include "monitor.h"

#include "fonts/fonts.h"
#include "input/layout.h"
#include "output/aspect.h"
#include "output/output.h"

#include <stdio.h>
#include <string.h>

enum {
    BOX_COLS = SETUP_COLS,
    SHOWN_ITEMS = SETUP_ROWS - 3,   // between the borders, above the help row; the rest scroll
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

static const char *const font_names[FONT_BUILTIN_SLOTS] = { "fortuna", "toshiba", "vga", "ibm", "tiny5" };

static const char *const resolution_names[FB_RES_COUNT] = {
    "640x480", "640x240", "320x240", "848x480", "848x240", "424x240",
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
// font slot), which Left/Right skip. They also skip the indexes `offered`
// (if any) refuses for the other settings (a 16:9 resolution on 4:3).

typedef struct {
    const char *label;
    int count;
    int (*get)(const TerminalSettings *s);
    void (*set)(TerminalSettings *s, int index);
    const char *(*name)(int index, char *buf, size_t size);
    bool (*offered)(const TerminalSettings *s, int index);
} Item;

static const char *font_name(int i, char *buf, size_t size)
{
    if (!setup_font_ok((uint8_t)i))
        return nullptr;
    const Font *f = fonts_get((uint16_t)i);
    snprintf(buf, size, "%s %dx%d", font_names[i], f->width, f->height);
    return buf;
}

static bool resolution_offered(const TerminalSettings *s, int i)
{
    return output_aspect_resolutions(s->aspect) & (1u << i);
}

static const char *layout_name(int i, char *buf, size_t size)
{
    (void)buf, (void)size;
    return layouts[i]->name;
}

static const char *number_name(int i, char *buf, size_t size)
{
    snprintf(buf, size, "%d", i);
    return buf;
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
NAMES(resolution_name, resolution_names)
NAMES(cursor_name, cursor_names)
NAMES(blink_name, blink_names)
NAMES(bold_name, bold_names)
NAMES(italic_name, italic_names)
NAMES(bell_name, bell_names)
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
FIELD(get_gray, set_gray, gray, uint8_t)
FIELD(get_layout, set_layout, layout, uint8_t)
FIELD(get_inset_rows, set_inset_rows, inset_rows, uint8_t)
FIELD(get_inset_cols, set_inset_cols, inset_cols, uint8_t)

// Monitor AUTO: no setting; while it is picked the screen shows the edge
// frame (framebuffer corner_dots.h) for the monitor's AUTO button.
static int get_none(const TerminalSettings *s)
{
    (void)s;
    return 0;
}

static void set_none(TerminalSettings *s, int i)
{
    (void)s, (void)i;
}

static const char *auto_name(int i, char *buf, size_t size)
{
    (void)i, (void)buf, (void)size;
    return "press AUTO";
}

// Aspect ratio: 0 = Auto (from the monitor's EDID), 1 = 4:3, 2 = 16:9; saved
// for the monitor shown on (monitor.h).
enum { ASPECT_AUTO, ASPECT_4_3, ASPECT_16_9, ASPECT_CHOICES };

static const char *aspect_text(OutputAspect a)
{
    return a == OUTPUT_ASPECT_16_9 ? "16:9" : "4:3";
}

static const char *aspect_name(int i, char *buf, size_t size)
{
    if (i == ASPECT_AUTO)
        snprintf(buf, size, "Auto (%s)", aspect_text(monitor_auto_aspect()));
    else
        snprintf(buf, size, "%s", aspect_text(i == ASPECT_16_9 ? OUTPUT_ASPECT_16_9 : OUTPUT_ASPECT_4_3));
    return buf;
}

static int get_aspect(const TerminalSettings *s)
{
    if (s->aspect_auto)
        return ASPECT_AUTO;
    return s->aspect == OUTPUT_ASPECT_16_9 ? ASPECT_16_9 : ASPECT_4_3;
}

// Back to 4:3, a 16:9 resolution becomes the 4:3 one with the same rows.
static void set_aspect(TerminalSettings *s, int i)
{
    s->aspect_auto = i == ASPECT_AUTO;
    s->aspect = i == ASPECT_AUTO   ? monitor_auto_aspect()
                : i == ASPECT_16_9 ? OUTPUT_ASPECT_16_9
                                   : OUTPUT_ASPECT_4_3;
    if (s->aspect == OUTPUT_ASPECT_4_3)
        s->resolution = output_narrow_resolution(s->resolution);
}

static int get_baud(const TerminalSettings *s)
{
    return baud_index(s->baud);
}

static void set_baud(TerminalSettings *s, int i)
{
    s->baud = speeds[i];
}

static const Item items[] = {
    { "Font", FONT_BUILTIN_SLOTS, get_font, set_font, font_name, nullptr },
    { "Aspect ratio", ASPECT_CHOICES, get_aspect, set_aspect, aspect_name, nullptr },
    { "Resolution", FB_RES_COUNT, get_resolution, set_resolution, resolution_name,
      resolution_offered },
    { "UART speed", sizeof speeds / sizeof speeds[0], get_baud, set_baud, baud_name, nullptr },
    { "Keyboard", LAYOUT_COUNT, get_layout, set_layout, layout_name, nullptr },
    { "Cursor shape", 3, get_cursor, set_cursor, cursor_name, nullptr },
    { "Cursor blink", 2, get_blink, set_blink, blink_name, nullptr },
    { "Bold", 3, get_bold, set_bold, bold_name, nullptr },
    { "Italic", 3, get_italic, set_italic, italic_name, nullptr },
    { "Bell", 2, get_bell, set_bell, bell_name, nullptr },
    { "Text color", 16, get_fg, set_fg, card_name, nullptr },
    { "Background", 16, get_bg, set_bg, card_name, nullptr },
    { "Gray as", 16, get_gray, set_gray, card_name, nullptr },
    { "Inset rows", TERMINAL_INSET_ROWS_MAX + 1, get_inset_rows, set_inset_rows, number_name, nullptr },
    { "Inset columns", TERMINAL_INSET_COLS_MAX + 1, get_inset_cols, set_inset_cols, number_name, nullptr },
    { "Monitor AUTO", 1, get_none, set_none, auto_name, nullptr },
};

enum {
    ITEM_COUNT = sizeof items / sizeof items[0],
    MONITOR_AUTO_ITEM = ITEM_COUNT - 1,
};

static int picked;
static int top;   // the first item shown

void setup_open(void)
{
    picked = 0;
    top = 0;
}

bool setup_edge_frame_wanted(void)
{
    return picked == MONITOR_AUTO_ITEM;
}

// Picks another item, scrolling the list so it shows.
static void pick(int item)
{
    picked = item;
    if (picked < top)
        top = picked;
    else if (picked >= top + SHOWN_ITEMS)
        top = picked - SHOWN_ITEMS + 1;
}

// The next value the card offers, wrapping around; the same one if no other.
static bool step(const Item *item, TerminalSettings *s, int dir)
{
    char buf[24];
    int now = item->get(s);
    for (int i = 1; i < item->count; i++) {
        int next = ((now + dir * i) % item->count + item->count) % item->count;
        if (item->name(next, buf, sizeof buf) != nullptr
            && (item->offered == nullptr || item->offered(s, next))) {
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
        pick((picked + ITEM_COUNT - 1) % ITEM_COUNT);
        return SETUP_KEPT;
    case KEY_DOWN:
        pick((picked + 1) % ITEM_COUNT);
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
    snprintf(padded, sizeof padded, "%-*.*s", BOX_COLS - 2, BOX_COLS - 2, inner);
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

// A mark on a border, near its right corner: more items that way.
static void put_mark(const Box *box, int row, const char *mark)
{
    font_draw_text(box->fb, (int16_t)(box->x + (BOX_COLS - 3) * box->font->width),
                   (int16_t)(box->y + row * box->font->height), box->font, BOX_FG, BOX_BG, mark,
                   strlen(mark));
}

void setup_draw(Framebuffer *fb, const Font *font, int x, int y, const TerminalSettings *settings)
{
    enum { ROWS = SETUP_ROWS };   // borders, the items shown and the help row
    Box box = { .fb = fb, .font = font, .x = x, .y = y };
    put_border(&box, 0, "┌", "┐", " Fortuna setup ");
    for (int row = 0; row < SHOWN_ITEMS && top + row < ITEM_COUNT; row++) {
        int i = top + row;
        char buf[24], inner[BOX_COLS + 8];
        const char *value = items[i].name(items[i].get(settings), buf, sizeof buf);
        if (value == nullptr)
            value = "?";   // terminal_set_settings keeps this from happening
        int pad = VALUE_COLS - (int)strlen(value);
        snprintf(inner, sizeof inner, " %-*s <%*s%s%*s>", LABEL_COLS, items[i].label,
                 (pad + 1) / 2, "", value, pad / 2, "");
        bool on = i == picked;
        put_inner(&box, 1 + row, inner, on ? PICKED_FG : BOX_FG, on ? PICKED_BG : BOX_BG);
    }
    // The help row has arrows (3 bytes each in UTF-8): padded by hand.
    put_row(&box, ROWS - 2, "│ ↕ choose  ↔ change  Esc done  │", BOX_FG, BOX_BG);
    put_border(&box, ROWS - 1, "└", "┘", "");
    if (top > 0)
        put_mark(&box, 0, "▲");
    if (top + SHOWN_ITEMS < ITEM_COUNT)
        put_mark(&box, ROWS - 1, "▼");
}
