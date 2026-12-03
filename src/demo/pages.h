// The demo's pages and sections (internal to the demo). demo.c owns the
// navigation; pages only draw.
#pragma once

#include "framebuffer/framebuffer.h"
#include "input/input_core.h"

#include <stddef.h>
#include <stdint.h>

// Height of the navigation bar demo.c draws at the bottom of every section
// page: once on single-buffer pages (which leave those rows alone), every
// frame on double-buffer ones (which may draw the whole screen).
enum { DEMO_FOOTER_HEIGHT = 16 };

typedef struct {
    const char *title;
    FbResolution resolution;
    bool double_buffer;
    // Draws frame `frame` (0 = the first since the page was entered). `full`
    // asks for the whole page: it is set for the first frame drawn into each
    // buffer. Otherwise only what moves needs drawing.
    void (*draw)(Framebuffer *fb, uint32_t frame, bool full);
    // Optional: keyboard and mouse events the navigation doesn't use (keys
    // other than the page keys, clicks above the footer, motion, the wheel).
    void (*input)(const InputEvent *ev);
} DemoPage;

typedef struct {
    const char *name;     // menu item
    const char *blurb;    // one line under it
    const DemoPage *const *pages;
    int page_count;       // 0 = not there yet (unless has_index): shown, but can't be opened
    // The API reference: opens on its index, Esc on a page goes back to it;
    // its pages (no `pages`, `page_count` from api_page_count) are drawn by
    // api_page_draw.
    bool has_index;
} DemoSection;

// ---- Menu (page_menu.c): the landing page --------------------------------

// 640x480, double buffer, the whole page every frame. The stars fly out of
// a point that follows the mouse pointer.
void menu_draw(Framebuffer *fb, uint32_t frame, int pointer_x, int pointer_y,
               const DemoSection *sections, int count, int selected);

// Index of the menu item at (x, y), or -1.
int menu_item_at(int x, int y, int count);

// ---- Section pages -----------------------------------------------------------

// Animations
extern const DemoPage page_plasma;
extern const DemoPage page_balls;
extern const DemoPage page_game;

// Color, text & images
extern const DemoPage page_palette;
extern const DemoPage page_text;
extern const DemoPage page_great_wave;
extern const DemoPage page_american_gothic;

// 3D wireframe
extern const DemoPage page_solids;
extern const DemoPage page_terrain;

// GUI
extern const DemoPage page_gui;

// Monitor
extern const DemoPage page_edid;

// ---- API reference (api_index.c) ---------------------------------------------

// Three levels: the index's main page (a tile per section), a section's
// page (its functions), and a page per function, numbered across the
// sections in order, so turning pages runs through them all.
int api_page_count(void);

// A function's page: 640x480, single buffer, drawn once.
void api_page_draw(Framebuffer *fb, int page);

// The footer's texts for a function's page: the keys, and where it is
// ("API > Drawing > fc_line 5/8").
void api_page_footer(int page, char *keys, size_t keys_size, char *where, size_t where_size);

// The index (main page or a section's page): 640x480, double buffer, the
// whole page every frame, its own footer included.
void api_index_draw(Framebuffer *fb);

// What a key or a click on the index asks for: a function's page (>= 0),
// nothing more (it moved or changed pages inside the index), or leaving the
// reference (Esc on the main page).
enum { API_INDEX_NONE = -1, API_INDEX_LEAVE = -2 };
int api_index_key(uint8_t hid);
int api_index_click(int x, int y, int width, int height);

// Selects the tile or function under the mouse, if any.
void api_index_hover(int x, int y);

// Back from a function's page: its section's page, the function selected.
void api_index_show_page(int page);

// The main page, its selected tile kept (entering from the menu).
void api_index_show_main(void);

// The main page, the first tile selected (the demo starting over).
void api_index_reset(void);
