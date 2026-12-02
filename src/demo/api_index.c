// The API reference's pages (one function each, two short ones together)
// and its index: every function by section, picked with the arrows and
// Enter or the mouse. 640x480, double buffer, redrawn every frame.
#include "api_doc.h"
#include "api_funcs.h"
#include "gfx.h"
#include "pages.h"

#include <stdio.h>
#include <string.h>

enum {
    KEY_ENTER = 0x28,
    KEY_SPACE = 0x2C,
    KEY_RIGHT = 0x4F,
    KEY_LEFT = 0x50,
    KEY_DOWN = 0x51,
    KEY_UP = 0x52,
    KEY_KP_ENTER = 0x58,
    COL_W = 200,
    ITEM_H = 17,
    HEADER_H = 21,
    TOP_Y = 50,
    SECTION_GAP = 6,
};

typedef struct {
    const char *name;
    int column;           // sections stack down their column
    const ApiFunc *funcs[8];
} IndexSection;

// In reading order, column by column: the same order as the pages, so Page
// Up / Page Down on a page walk the index from top to bottom.
static const IndexSection index_sections[] = {
    { "Setup", 0, { &api_fc_info, &api_fc_mode_switch, &api_fc_aspect_ratio } },
    { "Drawing", 0,
      { &api_fc_clear, &api_fc_pixel, &api_fc_pixels, &api_fc_pixels_colored, &api_fc_line,
        &api_fc_polyline, &api_fc_circle, &api_fc_rect } },
    { "Text & images", 1,
      { &api_fc_text, &api_fc_image, &api_fc_image_advanced, &api_fc_raw_pixels } },
    { "Uploads", 1,
      { &api_fc_upload_image, &api_fc_upload_font, &api_fc_delete_image, &api_fc_delete_font } },
    { "Screen", 1, { &api_fc_swap, &api_fc_show_fps, &api_fc_scroll } },
    { "Card", 2,
      { &api_fc_motion_events, &api_fc_pointer, &api_fc_defragment, &api_fc_echo,
        &api_fc_demo } },
    { "Events", 2,
      { &api_fc_parser_feed, &api_ev_keyboard, &api_ev_mouse_button, &api_ev_mouse_motion,
        &api_ev_info, &api_ev_echo } },
    { "Hardware", 2, { &api_hw_connector } },
};
enum { SECTIONS = sizeof index_sections / sizeof index_sections[0] };

// ---- Pages, in index order (column by column) --------------------------------------------------------

typedef struct {
    const char *section;
    const ApiFunc *a, *b;
} PageDef;

static const PageDef page_defs[API_PAGES] = {
    { "Setup", &api_fc_info, nullptr },
    { "Setup", &api_fc_mode_switch, nullptr },
    { "Setup", &api_fc_aspect_ratio, nullptr },
    { "Drawing", &api_fc_clear, nullptr },
    { "Drawing", &api_fc_pixel, nullptr },
    { "Drawing", &api_fc_pixels, nullptr },
    { "Drawing", &api_fc_pixels_colored, nullptr },
    { "Drawing", &api_fc_line, nullptr },
    { "Drawing", &api_fc_polyline, nullptr },
    { "Drawing", &api_fc_circle, nullptr },
    { "Drawing", &api_fc_rect, nullptr },
    { "Text & images", &api_fc_text, nullptr },
    { "Text & images", &api_fc_image, nullptr },
    { "Text & images", &api_fc_image_advanced, nullptr },
    { "Text & images", &api_fc_raw_pixels, nullptr },
    { "Uploads", &api_fc_upload_image, nullptr },
    { "Uploads", &api_fc_upload_font, nullptr },
    { "Uploads", &api_fc_delete_image, &api_fc_delete_font },
    { "Screen", &api_fc_swap, &api_fc_show_fps },
    { "Screen", &api_fc_scroll, nullptr },
    { "Card", &api_fc_motion_events, &api_fc_pointer },
    { "Card", &api_fc_defragment, nullptr },
    { "Card", &api_fc_echo, &api_fc_demo },
    { "Events", &api_fc_parser_feed, nullptr },
    { "Events", &api_ev_keyboard, nullptr },
    { "Events", &api_ev_mouse_button, nullptr },
    { "Events", &api_ev_mouse_motion, nullptr },
    { "Events", &api_ev_info, nullptr },
    { "Events", &api_ev_echo, nullptr },
    { "Hardware", &api_hw_connector, nullptr },
};

static void draw_page(Framebuffer *fb, int page, bool full)
{
    if (!full)
        return;
    if (page_defs[page].a == &api_hw_connector)
        api_connector_draw(fb);
    else
        api_draw_function_page(fb, page_defs[page].section, page_defs[page].a,
                               page_defs[page].b);
}

// DemoPage.draw has no argument for the page: one small function each.
#define PAGE_DRAW(n)                                                         \
    static void draw_##n(Framebuffer *fb, uint32_t frame, bool full)         \
    {                                                                        \
        (void)frame;                                                         \
        draw_page(fb, n, full);                                              \
    }                                                                        \
    static const DemoPage page_##n = { "API", FB_RES_640X480, false, draw_##n, nullptr };
PAGE_DRAW(0) PAGE_DRAW(1) PAGE_DRAW(2) PAGE_DRAW(3) PAGE_DRAW(4) PAGE_DRAW(5)
PAGE_DRAW(6) PAGE_DRAW(7) PAGE_DRAW(8) PAGE_DRAW(9) PAGE_DRAW(10) PAGE_DRAW(11)
PAGE_DRAW(12) PAGE_DRAW(13) PAGE_DRAW(14) PAGE_DRAW(15) PAGE_DRAW(16) PAGE_DRAW(17)
PAGE_DRAW(18) PAGE_DRAW(19) PAGE_DRAW(20) PAGE_DRAW(21) PAGE_DRAW(22) PAGE_DRAW(23)
PAGE_DRAW(24) PAGE_DRAW(25) PAGE_DRAW(26) PAGE_DRAW(27) PAGE_DRAW(28) PAGE_DRAW(29)

const DemoPage *const api_pages[API_PAGES] = {
    &page_0, &page_1, &page_2, &page_3, &page_4, &page_5, &page_6, &page_7,
    &page_8, &page_9, &page_10, &page_11, &page_12, &page_13, &page_14, &page_15,
    &page_16, &page_17, &page_18, &page_19, &page_20, &page_21, &page_22, &page_23,
    &page_24, &page_25, &page_26, &page_27, &page_28, &page_29,
};

// ---- The index ------------------------------------------------------------------

typedef struct {
    int section, item;
} Pick;

static Pick selected;

static int item_count(int s)
{
    int n = 0;
    while (n < 8 && index_sections[s].funcs[n] != nullptr)
        n++;
    return n;
}

static const ApiFunc *func_at(Pick p)
{
    return index_sections[p.section].funcs[p.item];
}

static int page_of(const ApiFunc *f)
{
    for (int i = 0; i < API_PAGES; i++)
        if (page_defs[i].a == f || page_defs[i].b == f)
            return i;
    return -1;
}

void api_index_show_page(int page)
{
    if (page < 0 || page >= API_PAGES)
        return;
    for (int s = 0; s < SECTIONS; s++)
        for (int i = 0; i < item_count(s); i++)
            if (index_sections[s].funcs[i] == page_defs[page].a)
                selected = (Pick){ s, i };
}

// Top-left of a section: below the sections before it in its column.
static void section_pos(int s, int *x, int *y)
{
    int col = index_sections[s].column;
    *x = 16 + col * 208;
    *y = TOP_Y;
    for (int k = 0; k < s; k++)
        if (index_sections[k].column == col)
            *y += HEADER_H + item_count(k) * ITEM_H + SECTION_GAP;
}

static void item_rect(int s, int i, int *x, int *y)
{
    section_pos(s, x, y);
    *y += HEADER_H + i * ITEM_H;
}

void api_index_draw(Framebuffer *fb, uint32_t frame)
{
    fb_clear(fb, C_BLACK);
    gfx_page_title(fb, "API REFERENCE", "the client library, one function per page",
                   "signature, parameters, SPI bytes, an example");
    const Font *ibm = gfx_ibm();
    const Font *small = gfx_fortuna();
    for (int s = 0; s < SECTIONS; s++) {
        const IndexSection *sec = &index_sections[s];
        int sx, sy;
        section_pos(s, &sx, &sy);
        gfx_text(fb, sx, sy, gfx_vga(), C_YELLOW, sec->name);
        fb_hline(fb, (int16_t)sx, (int16_t)(sy + 17), COL_W - 8, C_BLUE);
        for (int i = 0; i < item_count(s); i++) {
            int x, y;
            item_rect(s, i, &x, &y);
            bool on = selected.section == s && selected.item == i;
            if (on)
                fb_fill_rect(fb, (int16_t)(x - 4), (int16_t)(y - 1), COL_W - 4, ITEM_H, C_NAVY);
            gfx_text(fb, x, y, ibm, on ? C_YELLOW : C_WHITE, sec->funcs[i]->name);
            char op[8];
            snprintf(op, sizeof op, "%02X", sec->funcs[i]->opcode);
            if (sec->funcs[i]->signature == nullptr) {   // hardware: no opcode
                op[0] = '\0';
            } else if (sec->funcs[i]->event) {   // events: their type number, if any
                const char *prefix = "event type ";
                const char *cmd = sec->funcs[i]->command;
                bool typed = strncmp(cmd, prefix, strlen(prefix)) == 0;
                snprintf(op, sizeof op, "%s", typed ? cmd + strlen(prefix) : "");
            }
            gfx_text(fb, x + COL_W - 26, y + 1, small, on ? C_YELLOW : C_BLUE, op);
        }
    }
    // What the selected one does.
    const ApiFunc *f = func_at(selected);
    char line[96];
    if (f->event || f->signature == nullptr)
        snprintf(line, sizeof line, "%s  %s", f->name, f->command);
    else
        snprintf(line, sizeof line, "0x%02X  %s", f->opcode, f->command);
    gfx_text(fb, 16, 372, ibm, C_YELLOW, line);
    for (int i = 0; i < 3 && f->explain[i] != nullptr; i++)
        gfx_text(fb, 16, 392 + i * 15, small, C_CYAN, f->explain[i]);
    if (frame / 36 % 2 == 0)
        gfx_text(fb, 4, fb->height - 16, small, C_SKY,
                 "↑ ↓ ← → choose   Enter open   Esc menu");
    const char *where = "API reference";
    gfx_text(fb, fb->width - 4 - gfx_text_width(small, where), fb->height - 16, small, C_SKY,
             where);
}

int api_index_key(uint8_t hid)
{
    int n = item_count(selected.section);
    switch (hid) {
    case KEY_UP:
        if (selected.item > 0) {
            selected.item--;
        } else {
            selected.section = (selected.section + SECTIONS - 1) % SECTIONS;
            selected.item = item_count(selected.section) - 1;
        }
        break;
    case KEY_DOWN:
        if (selected.item < n - 1) {
            selected.item++;
        } else {
            selected.section = (selected.section + 1) % SECTIONS;
            selected.item = 0;
        }
        break;
    case KEY_LEFT:
    case KEY_RIGHT: {
        selected.section = (selected.section + (hid == KEY_RIGHT ? 1 : SECTIONS - 1)) % SECTIONS;
        int m = item_count(selected.section);
        if (selected.item >= m)
            selected.item = m - 1;
        break;
    }
    case KEY_ENTER:
    case KEY_KP_ENTER:
    case KEY_SPACE: return page_of(func_at(selected));
    }
    return -1;
}

static bool pick_at(int x, int y, Pick *p)
{
    for (int s = 0; s < SECTIONS; s++)
        for (int i = 0; i < item_count(s); i++) {
            int ix, iy;
            item_rect(s, i, &ix, &iy);
            if (x >= ix - 4 && x < ix - 4 + COL_W - 4 && y >= iy - 1 && y < iy - 1 + ITEM_H) {
                *p = (Pick){ s, i };
                return true;
            }
        }
    return false;
}

void api_index_hover(int x, int y)
{
    pick_at(x, y, &selected);
}

int api_index_page_at(int x, int y)
{
    Pick p;
    if (!pick_at(x, y, &p))
        return -1;
    selected = p;
    return page_of(func_at(p));
}
