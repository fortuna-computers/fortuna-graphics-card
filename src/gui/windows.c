#include "windows.h"

#include <stdio.h>

// A window (task 17.2: only the root, insets 0; the table comes in 17.3,
// insets in 17.4).
typedef struct {
    uint16_t id;
    GuiRect rect;         // outer rectangle, frame included, on screen
    uint8_t background;
} Window;

static struct {
    bool active;
    Window root;
    bool has_target;
    uint16_t target_window;
    GuiPart target_part;
} gui;

void gui_enter(Framebuffer *fb, GuiExposeFn expose)
{
    gui.active = true;
    gui.root = (Window){
        .id = GUI_ROOT,
        .rect = { 0, 0, (uint16_t)fb->width, (uint16_t)fb->height },
        .background = GUI_ROOT_BACKGROUND,
    };
    gui.has_target = true;
    gui.target_window = GUI_ROOT;
    gui.target_part = GUI_PART_CLIENT;
    fb_fill_rect(fb, 0, 0, gui.root.rect.w, gui.root.rect.h, gui.root.background);
    printf("gui: GUI mode %dx%d, root created\n", fb->width, fb->height);
    expose(GUI_ROOT, GUI_PART_CLIENT, (GuiRect){ 0, 0, gui.root.rect.w, gui.root.rect.h }, 0);
}

void gui_leave(void)
{
    if (!gui.active)
        return;
    gui.active = false;
    gui.has_target = false;
    printf("gui: left GUI mode, windows destroyed\n");
}

bool gui_active(void)
{
    return gui.active;
}

bool gui_set_target(uint16_t window, GuiPart part)
{
    gui.has_target = false;
    if (part != GUI_PART_CLIENT && part != GUI_PART_FRAME) {
        fprintf(stderr, "gui: set target on window %u: unknown part %d, no target now\n", window,
                (int)part);
        return false;
    }
    if (window != GUI_ROOT) {
        fprintf(stderr, "gui: set target: no window %u, no target now\n", window);
        return false;
    }
    gui.has_target = true;
    gui.target_window = window;
    gui.target_part = part;
    return true;
}

bool gui_has_target(void)
{
    return gui.has_target;
}

GuiRect gui_target_area(void)
{
    if (!gui.has_target)
        return (GuiRect){};
    // The root's client area is the whole window; its frame (insets 0) is
    // empty.
    if (gui.target_part == GUI_PART_FRAME)
        return (GuiRect){ gui.root.rect.x, gui.root.rect.y, 0, 0 };
    return gui.root.rect;
}
