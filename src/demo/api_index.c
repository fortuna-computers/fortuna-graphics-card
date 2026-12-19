// The API reference's navigation, three levels deep: the main page (a tile
// per section), a section's page (its functions, a line each, the selected
// one described below), and a page per function. Function pages are
// numbered across the sections in table order, so turning pages runs
// through them all. 640x480; the index pages redraw every frame.
#include "api_doc.h"
#include "api_funcs.h"
#include "gfx.h"
#include "pages.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

enum {
    KEY_ENTER = 0x28,
    KEY_ESCAPE = 0x29,
    KEY_BACKSPACE = 0x2A,
    KEY_SPACE = 0x2C,
    KEY_HOME = 0x4A,
    KEY_PAGE_UP = 0x4B,
    KEY_PAGE_DOWN = 0x4E,
    KEY_RIGHT = 0x4F,
    KEY_LEFT = 0x50,
    KEY_DOWN = 0x51,
    KEY_UP = 0x52,
    KEY_KP_ENTER = 0x58,
    // Main page: tiles in TILE_COLS columns.
    TILE_COLS = 3,
    TILE_W = 196,
    TILE_H = 86,
    TILE_X = 16,
    TILE_Y = 50,
    TILE_STEP_X = 206,
    TILE_STEP_Y = 96,
    // Section page: a row per function, the selected one described below.
    ROW_X = 16,
    ROW_Y = 48,
    ROW_W = 608,
    ROW_H = 34,
    DESCRIPTION_Y = 362,
};

// The sections in reading order (the main page's tiles, row by row) and
// their entries in page order.
static const ApiSection sections[] = {
    { "Setup", { "What the card has; modes", "and the monitor's shape" }, "functions",
      { { &api_fc_info, "Ask what the card is and has: an info answer comes back" },
        { &api_fc_mode_switch, "Terminal, graphics (single or double buffer) or GUI mode" },
        { &api_fc_aspect_ratio, "Tell the card the monitor is 4:3 or 16:9" } } },
    { "Drawing", { "Pixels, lines, circles,", "rectangles, polygons" }, "functions",
      { { &api_fc_clear, "Fill the whole screen (or target) with one color" },
        { &api_fc_pixel, "One pixel" },
        { &api_fc_pixels, "Many pixels of one color" },
        { &api_fc_pixels_colored, "Many pixels, each with its own color" },
        { &api_fc_line, "A line between two points, both ends drawn" },
        { &api_fc_polyline, "Connected lines, or a filled polygon" },
        { &api_fc_circle, "A circle, outlined or filled" },
        { &api_fc_rect, "A rectangle, outlined or filled" },
        { &api_fc_dotted_line, "Every other pixel of a straight line" },
        { &api_fc_dotted_rect, "A dotted outline: a focus ring" },
        { &api_fc_bevel_rect, "A two-color outline: a raised or sunken edge" } } },
    { "Text & images", { "Fonts, images from slots,", "raw pixels" }, "functions",
      { { &api_fc_text, "A line of UTF-8 text in a font slot" },
        { &api_fc_image, "An uploaded image, whole" },
        { &api_fc_image_advanced, "Part of an image, flipped or rotated" },
        { &api_fc_raw_pixels, "A rectangle of pixels sent with the command" } } },
    { "Uploads", { "Store images and fonts", "on the card" }, "functions",
      { { &api_fc_upload_image, "Store an FVB image in a slot" },
        { &api_fc_upload_font, "Store an FVF font in a slot" },
        { &api_fc_delete_image, "Free an image slot" },
        { &api_fc_delete_font, "Free an uploaded font's slot" } } },
    { "Screen", { "Swaps, frame rate, scrolling,", "double-buffered windows" }, "functions",
      { { &api_fc_swap, "Show what was drawn, at the next VSync" },
        { &api_fc_show_fps, "Swaps per second, in a corner" },
        { &api_fc_scroll, "Move the screen's (or a window's) contents" },
        { &api_fc_double_buffer, "A back buffer for a window (GUI mode)" },
        { &api_fc_swap_window, "Show a window's back buffer at the next VSync" },
        { &api_fc_frame_events, "An event when each swap reaches the screen" } } },
    { "Card", { "Mouse, memory, echo,", "screenshots, the demo" }, "functions",
      { { &api_fc_motion_events, "Turn mouse-motion events on or off" },
        { &api_fc_pointer, "Show or hide the mouse pointer" },
        { &api_fc_defragment, "Pack uploads so the free memory is one block" },
        { &api_fc_echo, "Get a byte back: is the stream in sync?" },
        { &api_fc_screenshot_start, "Capture the screen, or part of it, as an FVB file" },
        { &api_fc_screenshot_next, "The next piece of the screenshot" },
        { &api_fc_demo, "Start this demo" } } },
    { "Events", { "What the card sends:", "keys, mouse, answers" }, "pages",
      { { &api_fc_parser_feed, "Turn the bytes from the card into events" },
        { &api_ev_keyboard, "A key pressed or released" },
        { &api_ev_mouse_button, "A mouse button pressed or released, the wheel" },
        { &api_ev_mouse_motion, "The mouse moved" },
        { &api_ev_info, "The answer to fc_info" },
        { &api_ev_echo, "The answer to fc_echo" },
        { &api_ev_screenshot, "A piece of a screenshot's FVB file" },
        { &api_ev_frame_shown, "A swap reached the screen, at this VSync" } } },
    { "Windows", { "GUI mode: create, move,", "focus, frames, zones" }, "functions",
      { { &api_fc_create_window, "A new window, or a popup" },
        { &api_fc_destroy_window, "Remove a window" },
        { &api_fc_configure_window, "Move or resize a window" },
        { &api_fc_set_focus, "Give a window the keyboard and raise it" },
        { &api_fc_set_target, "Draw into a window's client area or frame" },
        { &api_fc_set_insets, "Change a window's frame widths" },
        { &api_fc_define_zone_set, "Frame zones: move, resize, buttons" },
        { &api_fc_window_zone_set, "Which zone set a window's frame uses" },
        { &api_fc_set_background, "The color the card fills new areas with" },
        { &api_fc_set_clip, "Keep drawing inside a rectangle (widgets)" } } },
    { "Window events", { "GUI mode: repaint, moved,", "resize, buttons, focus" }, "events",
      { { &api_ev_expose, "Repaint this part of a window" },
        { &api_ev_configured, "Where the card put a window" },
        { &api_ev_resize_requested, "The rubber band let go: configure, or not" },
        { &api_ev_frame_button, "A frame button pressed or released" },
        { &api_ev_focus_changed, "The keyboard focus moved" } } },
    { "Guides", { "A first window; writing", "a window manager" }, "guides",
      { { &api_guide_first_window, "The code that opens a window and paints it" },
        { &api_guide_window_manager, "Events, keys, modifiers, frames, zones, focus" } } },
    { "Hardware", { "The host connector and", "the UART header" }, "page",
      { { &api_hw_connector, "J3 host connector and J5 UART header, pin by pin" } } },
};
enum { SECTIONS = sizeof sections / sizeof sections[0] };

static int entry_count(int s)
{
    int n = 0;
    while (n < API_MAX_ENTRIES && sections[s].entries[n].func != nullptr)
        n++;
    return n;
}

int api_section_count(void)
{
    return SECTIONS;
}

const ApiSection *api_section(int s, int *entries)
{
    if (s < 0 || s >= SECTIONS) {
        fprintf(stderr, "demo: no API section %d\n", s);
        return nullptr;
    }
    *entries = entry_count(s);
    return &sections[s];
}

// ---- Pages -----------------------------------------------------------------------

int api_page_count(void)
{
    int n = 0;
    for (int s = 0; s < SECTIONS; s++)
        n += entry_count(s);
    return n;
}

static int first_page(int s)
{
    int n = 0;
    for (int k = 0; k < s; k++)
        n += entry_count(k);
    return n;
}

// The section and entry of a page; false for a page out of range.
static bool page_entry(int page, int *section, int *entry)
{
    for (int s = 0; s < SECTIONS; s++) {
        int n = entry_count(s);
        if (page < n) {
            *section = s;
            *entry = page;
            return page >= 0;
        }
        page -= n;
    }
    return false;
}

void api_page_draw(Framebuffer *fb, int page)
{
    int s, e;
    if (!page_entry(page, &s, &e)) {
        fprintf(stderr, "demo: no API page %d\n", page);
        return;
    }
    api_draw_function_page(fb, sections[s].name, sections[s].entries[e].func);
}

void api_page_footer(int page, char *keys, size_t keys_size, char *where, size_t where_size)
{
    int s, e;
    if (!page_entry(page, &s, &e)) {
        snprintf(keys, keys_size, "Esc back");
        snprintf(where, where_size, "API");
        return;
    }
    snprintf(keys, keys_size, "◄ ► page    Esc %s", sections[s].name);
    snprintf(where, where_size, "API > %s > %s %d/%d", sections[s].name,
             sections[s].entries[e].func->name, e + 1, entry_count(s));
}

// ---- Where the index is ----------------------------------------------------------

static struct {
    bool in_section;   // false: the main page
    int section;       // the selected tile, or the section shown
    int entry;         // the selected entry on entry_section's page
    int entry_section; // the main page moves `section` on its own
} at;

void api_index_reset(void)
{
    at.in_section = false;
    at.section = 0;
    at.entry = 0;
    at.entry_section = 0;
}

void api_index_show_main(void)
{
    at.in_section = false;
}

void api_index_show_page(int page)
{
    int s, e;
    if (!page_entry(page, &s, &e))
        return;
    at.in_section = true;
    at.section = s;
    at.entry = e;
    at.entry_section = s;
}

// Opening a section other than the one the selection is in starts at its
// first entry.
static void open_section(int s)
{
    if (s != at.entry_section)
        at.entry = 0;
    at.entry_section = s;
    at.section = s;
    at.in_section = true;
}

static void step_section(int delta)
{
    open_section((at.section + delta + SECTIONS) % SECTIONS);
}

static int open_entry(void)
{
    return first_page(at.section) + at.entry;
}

// ---- Drawing ---------------------------------------------------------------------

static void draw_footer(Framebuffer *fb, const char *keys, const char *where)
{
    const Font *small = gfx_fortuna();
    int y = fb->height - DEMO_FOOTER_HEIGHT + 1;
    gfx_text(fb, 4, y, small, C_SKY, keys);
    gfx_text(fb, fb->width - 4 - gfx_text_width(small, where), y, small, C_SKY, where);
}

static void tile_pos(int s, int *x, int *y)
{
    *x = TILE_X + s % TILE_COLS * TILE_STEP_X;
    *y = TILE_Y + s / TILE_COLS * TILE_STEP_Y;
}

static void draw_main(Framebuffer *fb)
{
    gfx_page_title(fb, "API REFERENCE", "the client library: commands, events",
                   "a section, then a function, then its page");
    const Font *small = gfx_fortuna();
    for (int s = 0; s < SECTIONS; s++) {
        int x, y;
        tile_pos(s, &x, &y);
        bool on = s == at.section;
        if (on)
            fb_fill_rect(fb, (int16_t)x, (int16_t)y, TILE_W, TILE_H, C_NAVY);
        fb_rect(fb, (int16_t)x, (int16_t)y, TILE_W, TILE_H, on ? C_YELLOW : C_BLUE);
        gfx_text(fb, x + 8, y + 6, gfx_vga(), C_YELLOW, sections[s].name);
        for (int i = 0; i < 2; i++)
            gfx_text(fb, x + 8, y + 28 + i * 15, small, C_CYAN, sections[s].blurb[i]);
        char count[32];
        snprintf(count, sizeof count, "%d %s", entry_count(s), sections[s].unit);
        gfx_text(fb, x + 8, y + TILE_H - 19, small, on ? C_WHITE : C_BLUE, count);
    }
    draw_footer(fb, "↑ ↓ ← → choose   Enter open   Esc menu",
                "API reference");
}

// What the entry is, on the right of its name: "0x27 Rectangle", "event type 5".
static void entry_kind(const ApiFunc *f, char *out, size_t size)
{
    if (f->event || f->signature == nullptr)
        snprintf(out, size, "%s", f->command);
    else
        snprintf(out, size, "0x%02X  %s", f->opcode, f->command);
}

// A row's height on this section's page: ROW_H, less when the entries
// would run into the description (10 entries: 31).
static int row_h(void)
{
    int n = entry_count(at.section);
    int fit = (DESCRIPTION_Y - ROW_Y) / (n > 0 ? n : 1);
    return fit < ROW_H ? fit : ROW_H;
}

static void row_pos(int e, int *x, int *y)
{
    *x = ROW_X;
    *y = ROW_Y + e * row_h();
}

static void draw_section(Framebuffer *fb)
{
    const ApiSection *sec = &sections[at.section];
    char title[32];
    snprintf(title, sizeof title, "%s", sec->name);
    for (char *c = title; *c != '\0'; c++)
        *c = (char)toupper((unsigned char)*c);
    gfx_page_title(fb, title, sec->blurb[0], sec->blurb[1]);
    const Font *small = gfx_fortuna();
    int n = entry_count(at.section);
    for (int e = 0; e < n; e++) {
        const ApiEntry *entry = &sec->entries[e];
        int x, y;
        row_pos(e, &x, &y);
        bool on = e == at.entry;
        if (on)
            fb_fill_rect(fb, (int16_t)(x - 4), (int16_t)y, ROW_W + 8, (uint16_t)(row_h() - 2), C_NAVY);
        gfx_text(fb, x, y + 1, gfx_ibm(), on ? C_YELLOW : C_WHITE, entry->func->name);
        char kind[48];
        entry_kind(entry->func, kind, sizeof kind);
        gfx_text(fb, x + ROW_W - gfx_text_width(small, kind), y + 2, small,
                 on ? C_YELLOW : C_BLUE, kind);
        gfx_text(fb, x + 16, y + 17, small, C_CYAN, entry->summary);
    }
    // The selected one, in full.
    fb_hline(fb, ROW_X, DESCRIPTION_Y, ROW_W, C_BLUE);
    const ApiFunc *f = sec->entries[at.entry].func;
    for (int i = 0; i < API_MAX_EXPLAIN && f->explain[i] != nullptr; i++)
        gfx_text(fb, ROW_X, DESCRIPTION_Y + 8 + i * 15, small, C_WHITE, f->explain[i]);
    char where[48];
    snprintf(where, sizeof where, "API > %s", sec->name);
    draw_footer(fb,
                "↑ ↓ choose   Enter open   ◄ ► section   Esc sections",
                where);
}

void api_index_draw(Framebuffer *fb)
{
    fb_clear(fb, C_BLACK);
    if (at.in_section)
        draw_section(fb);
    else
        draw_main(fb);
}

// ---- Keys and mouse --------------------------------------------------------------

static int main_key(uint8_t hid)
{
    switch (hid) {
    case KEY_LEFT: at.section = (at.section + SECTIONS - 1) % SECTIONS; break;
    case KEY_RIGHT: at.section = (at.section + 1) % SECTIONS; break;
    case KEY_UP:
        if (at.section >= TILE_COLS)
            at.section -= TILE_COLS;
        break;
    case KEY_DOWN:
        if (at.section + TILE_COLS < SECTIONS)
            at.section += TILE_COLS;
        break;
    case KEY_ENTER:
    case KEY_KP_ENTER:
    case KEY_SPACE: open_section(at.section); break;
    case KEY_ESCAPE:
    case KEY_BACKSPACE:
    case KEY_HOME: return API_INDEX_LEAVE;
    }
    return API_INDEX_NONE;
}

static int section_key(uint8_t hid)
{
    int n = entry_count(at.section);
    switch (hid) {
    case KEY_UP: at.entry = (at.entry + n - 1) % n; break;
    case KEY_DOWN: at.entry = (at.entry + 1) % n; break;
    case KEY_LEFT:
    case KEY_PAGE_UP: step_section(-1); break;
    case KEY_RIGHT:
    case KEY_PAGE_DOWN: step_section(1); break;
    case KEY_ENTER:
    case KEY_KP_ENTER:
    case KEY_SPACE: return open_entry();
    case KEY_ESCAPE:
    case KEY_BACKSPACE:
    case KEY_HOME: api_index_show_main(); break;
    }
    return API_INDEX_NONE;
}

int api_index_key(uint8_t hid)
{
    return at.in_section ? section_key(hid) : main_key(hid);
}

// The tile or row under (x, y), or -1.
static int item_at(int x, int y)
{
    if (!at.in_section) {
        for (int s = 0; s < SECTIONS; s++) {
            int tx, ty;
            tile_pos(s, &tx, &ty);
            if (x >= tx && x < tx + TILE_W && y >= ty && y < ty + TILE_H)
                return s;
        }
        return -1;
    }
    for (int e = 0; e < entry_count(at.section); e++) {
        int rx, ry;
        row_pos(e, &rx, &ry);
        if (x >= rx - 4 && x < rx + ROW_W + 4 && y >= ry && y < ry + row_h())
            return e;
    }
    return -1;
}

void api_index_hover(int x, int y)
{
    int i = item_at(x, y);
    if (i < 0)
        return;
    if (at.in_section)
        at.entry = i;
    else
        at.section = i;
}

// The footer's thirds, as on the function pages: previous, up, next.
static int footer_click(int x, int width)
{
    int third = x * 3 / width;
    if (!at.in_section) {
        if (third == 1)
            return API_INDEX_LEAVE;
        at.section = (at.section + (third == 0 ? SECTIONS - 1 : 1)) % SECTIONS;
        return API_INDEX_NONE;
    }
    if (third == 1)
        api_index_show_main();
    else
        step_section(third == 0 ? -1 : 1);
    return API_INDEX_NONE;
}

int api_index_click(int x, int y, int width, int height)
{
    if (y >= height - DEMO_FOOTER_HEIGHT)
        return footer_click(x, width);
    int i = item_at(x, y);
    if (i < 0)
        return API_INDEX_NONE;
    if (!at.in_section) {
        open_section(i);
        return API_INDEX_NONE;
    }
    at.entry = i;
    return open_entry();
}
