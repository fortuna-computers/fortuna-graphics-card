#include "graphics_setup.h"

#include "fonts/builtin.h"
#include "fonts/font.h"
#include "framebuffer/box_overlay.h"
#include "input_core.h"
#include "layout.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

enum {
    // The terminal menu's look (terminal/setup.c), in an 8-pixel-wide font
    // so the box is a whole number of bytes wide (box_overlay.h).
    COLS = 33,
    ROWS = 5,   // borders, two items, the help row
    LABEL_COLS = 13,
    VALUE_COLS = 14,
    BOX_FG = 15,   // white
    BOX_BG = 1,    // navy blue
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

enum { ITEM_ASPECT, ITEM_KEYBOARD, ITEM_COUNT, ASPECT_CHOICES = 3 };

static const Font *const font = &font_vga;   // 8x16: the box is 264x80

// Core 0 -> Core 1, one word so it is read whole: bit 0 allowed, bits 1-2
// the aspect choice, bit 3 Auto gives 16:9, bits 8-15 the layout.
static atomic_uint published;
// Core 1 -> Core 0: bit 31 a result waiting, bits 1-2 aspect, bits 8-15 layout.
static atomic_uint result;
enum { RESULT_WAITING = 1u << 31 };

// Core 1 only.
static Framebuffer *open_on;   // null when closed
static GraphicsSetupChoice shown;
static OutputAspect automatic;
static int picked;
static uint8_t held[256 / 8];  // keys whose press the menu took: their release is its too

static unsigned pack(GraphicsSetupChoice c)
{
    return (unsigned)c.aspect << 1 | (unsigned)c.layout << 8;
}

static GraphicsSetupChoice unpack(unsigned word)
{
    return (GraphicsSetupChoice){ .aspect = (GraphicsSetupAspect)(word >> 1 & 3),
                                  .layout = (uint8_t)(word >> 8) };
}

void graphics_setup_publish(bool allowed, GraphicsSetupChoice now, OutputAspect automatic_aspect)
{
    unsigned word = pack(now) | (allowed ? 1u : 0) | (automatic_aspect == OUTPUT_ASPECT_16_9 ? 8u : 0);
    atomic_store_explicit(&published, word, memory_order_release);
}

bool graphics_setup_take_result(GraphicsSetupChoice *out)
{
    unsigned word = atomic_exchange_explicit(&result, 0, memory_order_acq_rel);
    if (!(word & RESULT_WAITING))
        return false;
    *out = unpack(word);
    return true;
}

bool graphics_setup_is_open(void)
{
    return open_on != nullptr;
}

// ---- drawing ------------------------------------------------------------------

static const char *aspect_text(OutputAspect a)
{
    return a == OUTPUT_ASPECT_16_9 ? "16:9" : "4:3";
}

static const char *value_text(int item, char *buf, size_t size)
{
    if (item == ITEM_KEYBOARD)
        return layouts[shown.layout]->name;
    switch (shown.aspect) {
    case GRAPHICS_SETUP_AUTO:
        snprintf(buf, size, "Auto (%s)", aspect_text(automatic));
        return buf;
    case GRAPHICS_SETUP_16_9:
        return "16:9";
    default:
        return "4:3";
    }
}

static void put(Framebuffer *fb, int x, int y, int col, int row, const char *utf8, uint8_t fg, uint8_t bg)
{
    font_draw_text(fb, (int16_t)(x + col * font->width), (int16_t)(y + row * font->height), font,
                   fg, bg, utf8, strlen(utf8));
}

static void put_border(Framebuffer *fb, int x, int y, int row, const char *left, const char *right,
                       const char *title)
{
    char line[COLS * 3 + 1] = "";
    int title_len = (int)strlen(title);
    int before = (COLS - 2 - title_len) / 2;
    strcat(line, left);
    for (int i = 0; i < COLS - 2; i++) {
        if (i == before && title_len > 0) {
            strcat(line, title);
            i += title_len - 1;
        } else {
            strcat(line, "─");
        }
    }
    strcat(line, right);
    put(fb, x, y, 0, row, line, BOX_FG, BOX_BG);
}

static void draw_box(Framebuffer *fb, int x, int y)
{
    static const char *const labels[ITEM_COUNT] = { "Aspect ratio", "Keyboard" };
    put_border(fb, x, y, 0, "┌", "┐", " Fortuna setup ");
    for (int i = 0; i < ITEM_COUNT; i++) {
        char buf[24], inner[COLS + 8];
        const char *value = value_text(i, buf, sizeof buf);
        int pad = VALUE_COLS - (int)strlen(value);
        snprintf(inner, sizeof inner, " %-*s <%*s%s%*s>", LABEL_COLS, labels[i], (pad + 1) / 2, "",
                 value, pad / 2, "");
        char padded[COLS];
        snprintf(padded, sizeof padded, "%-*.*s", COLS - 2, COLS - 2, inner);
        bool on = i == picked;
        put(fb, x, y, 0, 1 + i, "│", BOX_FG, BOX_BG);
        put(fb, x, y, 1, 1 + i, padded, on ? PICKED_FG : BOX_FG, on ? PICKED_BG : BOX_BG);
        put(fb, x, y, COLS - 1, 1 + i, "│", BOX_FG, BOX_BG);
    }
    // The arrows are 3 bytes each in UTF-8: padded by hand.
    put(fb, x, y, 0, ROWS - 2, "│ ↕ choose  ↔ change  Esc done  │", BOX_FG, BOX_BG);
    put_border(fb, x, y, ROWS - 1, "└", "┘", "");
}

static void paint(Framebuffer *strip, int top, void *context)
{
    (void)context;
    draw_box(strip, 0, -top);
}

static bool show(void)
{
    return fb_box_show(open_on, COLS * font->width, ROWS * font->height, paint, nullptr);
}

// ---- keys ---------------------------------------------------------------------

static void open_menu(Framebuffer *fb)
{
    unsigned word = atomic_load_explicit(&published, memory_order_acquire);
    shown = unpack(word);
    if (shown.layout >= LAYOUT_COUNT)
        shown.layout = 0;
    automatic = word & 8u ? OUTPUT_ASPECT_16_9 : OUTPUT_ASPECT_4_3;
    picked = ITEM_ASPECT;
    open_on = fb;
    if (!show()) {
        open_on = nullptr;
        return;
    }
    printf("graphics setup: menu open\n");
}

static void close_menu(void)
{
    fb_box_hide(open_on);
    open_on = nullptr;
    atomic_store_explicit(&result, RESULT_WAITING | pack(shown), memory_order_release);
    static const char *const aspect_names[] = { "Auto", "4:3", "16:9" };
    printf("graphics setup: menu closed, aspect ratio %s, keyboard %s\n", aspect_names[shown.aspect],
           layouts[shown.layout]->name);
}

static void step(int dir)
{
    if (picked == ITEM_ASPECT) {
        shown.aspect = (GraphicsSetupAspect)(((int)shown.aspect + dir + ASPECT_CHOICES) % ASPECT_CHOICES);
    } else {
        shown.layout = (uint8_t)((shown.layout + dir + LAYOUT_COUNT) % LAYOUT_COUNT);
        input_set_layout(layouts[shown.layout]);   // at once, for the keys after these
    }
}

// A press while the menu is open.
static void menu_key(uint8_t hid)
{
    switch (hid) {
    case KEY_UP:
    case KEY_DOWN:
        picked = (picked + 1) % ITEM_COUNT;   // two items: up and down both go to the other
        break;
    case KEY_LEFT:
    case KEY_RIGHT:
        step(hid == KEY_RIGHT ? 1 : -1);
        break;
    case KEY_ESCAPE:
    case KEY_ENTER:
    case KEY_KP_ENTER:
    case KEY_F12:
        close_menu();
        return;
    default:
        return;
    }
    show();
}

static bool is_held(uint8_t hid)
{
    return held[hid / 8] & (1u << (hid % 8));
}

static void set_held(uint8_t hid, bool on)
{
    if (on)
        held[hid / 8] |= (uint8_t)(1u << (hid % 8));
    else
        held[hid / 8] &= (uint8_t)~(1u << (hid % 8));
}

bool graphics_setup_key(Framebuffer *fb, uint8_t hid, bool pressed, uint8_t modifiers)
{
    if (!pressed) {
        bool mine = is_held(hid);
        set_held(hid, false);
        return mine;
    }
    if (graphics_setup_is_open()) {
        menu_key(hid);
    } else {
        bool allowed = atomic_load_explicit(&published, memory_order_acquire) & 1u;
        if (hid != KEY_F12 || !(modifiers & INPUT_MOD_CTRL) || !allowed || fb == nullptr)
            return false;
        open_menu(fb);
        if (!graphics_setup_is_open())
            return false;   // logged: the host gets the key as before
    }
    set_held(hid, true);
    return true;
}

void graphics_setup_reset(void)
{
    if (open_on != nullptr)
        fb_box_hide(open_on);
    open_on = nullptr;
    memset(held, 0, sizeof held);
    atomic_store(&result, 0);
}
