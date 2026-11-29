// The demo's pages and sections (internal to the demo). demo.c owns the
// navigation; pages only draw.
#pragma once

#include "framebuffer/framebuffer.h"
#include "input/input_core.h"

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

// Animations
extern const DemoPage page_plasma;
extern const DemoPage page_balls;
extern const DemoPage page_copper;

// Color, text & images
extern const DemoPage page_palette;
extern const DemoPage page_text;
extern const DemoPage page_great_wave;
extern const DemoPage page_american_gothic;

// 3D wireframe
extern const DemoPage page_solids;
extern const DemoPage page_terrain;

// API reference
extern const DemoPage page_api_shapes;
extern const DemoPage page_api_pixels;
extern const DemoPage page_api_text_images;
extern const DemoPage page_api_uploads;
extern const DemoPage page_api_screen;
extern const DemoPage page_api_card;
