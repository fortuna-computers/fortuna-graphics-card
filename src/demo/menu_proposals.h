// Temporary: five landing-page designs for Andre to choose from (F1-F5 on
// the menu). Once one is chosen, it stays and this goes.
#pragma once

#include "pages.h"

enum { MENU_PROPOSALS = 5 };

typedef struct {
    void (*draw)(Framebuffer *fb, uint32_t frame, int pointer_x, int pointer_y,
                 const DemoSection *sections, int count, int selected);
    int (*item_at)(int x, int y, int count);
} MenuDesign;

// Shared parts (page_menu.c): "FORTUNA" in the VGA font at sx x sy per
// pixel, centred on cx, waving `wave` pixels, in rainbow rows or white.
void menu_logo(Framebuffer *fb, uint32_t frame, int cx, int y0, int sx, int sy, int wave,
               bool rainbow);
void menu_stars(Framebuffer *fb, int px, int py);

// menu_proposals.c
#define MENU_DESIGN(name)                                                                  \
    void menu_##name##_draw(Framebuffer *fb, uint32_t frame, int pointer_x, int pointer_y, \
                            const DemoSection *sections, int count, int selected);         \
    int menu_##name##_item_at(int x, int y, int count);
MENU_DESIGN(sunset)
MENU_DESIGN(tiles)
MENU_DESIGN(copper)
MENU_DESIGN(spec)
#undef MENU_DESIGN
