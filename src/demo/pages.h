// The demo's pages and sections (internal to the demo). demo.c owns the
// navigation; pages only draw.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Height of the navigation bar demo.c draws at the bottom of every section
// page; pages leave those rows alone.
enum { DEMO_FOOTER_HEIGHT = 16 };

typedef struct {
    const char *title;
    FbResolution resolution;
    bool double_buffer;
    // Draws frame `frame` (0 = the first since the page was entered). `full`
    // asks for the whole page: it is set for the first frame drawn into each
    // buffer. Otherwise only what moves needs drawing.
    void (*draw)(Framebuffer *fb, uint32_t frame, bool full);
} DemoPage;

typedef struct {
    const char *name;     // menu item
    const char *blurb;    // one line under it
    const DemoPage *const *pages;
    int page_count;       // 0 = not there yet: shown, but can't be opened
} DemoSection;

// ---- Menu (page_menu.c): the landing page --------------------------------

// 640x480, double buffer, the whole page every frame. The stars fly out of
// a point that follows the mouse pointer.
void menu_draw(Framebuffer *fb, uint32_t frame, int pointer_x, int pointer_y,
               const DemoSection *sections, int count, int selected);

// Index of the menu item at (x, y), or -1.
int menu_item_at(int x, int y, int count);

// ---- Section pages -----------------------------------------------------------

extern const DemoPage page_api_shapes;
