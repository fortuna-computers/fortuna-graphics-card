#include "windows.h"

#include "region.h"

#include <stdio.h>

// A window. Task 17.3: no insets yet, so the client area is the whole
// window and the frame is empty.
typedef struct {
    uint16_t id;
    GuiRect rect;         // outer rectangle, frame included, on screen
    uint8_t background;
    uint8_t flags;
} Window;

static struct {
    bool active;
    Framebuffer *fb;
    GuiExposeFn expose;
    // Bottom to top: the root, normal windows, then popups.
    Window stack[FORTUNA_GUI_MAX_WINDOWS];
    int count;
    bool has_target;
    uint16_t target_window;
    GuiPart target_part;
    Region target_region;   // the target part's visible region, the fb's clip
    Region exposed;         // scratch: what a change shows of one window
} gui;

static int max_int(int a, int b) { return a > b ? a : b; }
static int min_int(int a, int b) { return a < b ? a : b; }

// The part of a rectangle that is on screen.
static FbRect on_screen(GuiRect r)
{
    FbRect box = {
        (int16_t)max_int(r.x, 0), (int16_t)max_int(r.y, 0),
        (int16_t)min_int(r.x + r.w, gui.fb->width), (int16_t)min_int(r.y + r.h, gui.fb->height),
    };
    return rect_empty(box) ? (FbRect){} : box;
}

static int find(uint16_t id)
{
    for (int i = 0; i < gui.count; i++)
        if (gui.stack[i].id == id)
            return i;
    return -1;
}

// What window i shows of `within` (screen): within minus every window above.
static void visible(int i, FbRect within, Region *out)
{
    region_set(out, rect_intersect(on_screen(gui.stack[i].rect), within));
    for (int j = i + 1; j < gui.count && out->count > 0; j++)
        if (!region_subtract(out, on_screen(gui.stack[j].rect)))
            fprintf(stderr, "gui: window %u shows in too many pieces; some of it stays blank\n",
                    gui.stack[i].id);
}

// The target part's visible region becomes the framebuffer's clip, with the
// part's origin. Called whenever the windows or the target change.
static void update_clip(void)
{
    int i = gui.has_target ? find(gui.target_window) : -1;
    if (i < 0 || gui.target_part == GUI_PART_FRAME) {
        // No target, or a frame (empty until insets, task 17.4).
        gui.target_region.count = 0;
        fb_set_clip(gui.fb, 0, 0, gui.target_region.boxes, 0);
        return;
    }
    const Window *w = &gui.stack[i];
    visible(i, on_screen(w->rect), &gui.target_region);
    fb_set_clip(gui.fb, w->rect.x, w->rect.y, gui.target_region.boxes, gui.target_region.count);
}

// Window i shows `area` (screen region) again: fill it with the background,
// then report it in the client's coordinates, one rectangle per box, or one
// around them all past GUI_EXPOSE_RECTS.
static void expose(int i, const Region *area)
{
    if (area->count == 0)
        return;
    const Window *w = &gui.stack[i];
    if (w->background != GUI_BACKGROUND_NONE) {
        fb_clip_none(gui.fb);
        for (int k = 0; k < area->count; k++) {
            const FbRect *b = &area->boxes[k];
            fb_fill_rect(gui.fb, b->left, b->top, (uint16_t)(b->right - b->left),
                         (uint16_t)(b->bottom - b->top), w->background);
        }
    }
    FbRect whole = region_bounds(area);
    bool merged = area->count > GUI_EXPOSE_RECTS;
    int n = merged ? 1 : area->count;
    for (int k = 0; k < n; k++) {
        const FbRect *b = merged ? &whole : &area->boxes[k];
        GuiRect r = { (int16_t)(b->left - w->rect.x), (int16_t)(b->top - w->rect.y),
                      (uint16_t)(b->right - b->left), (uint16_t)(b->bottom - b->top) };
        gui.expose(w->id, GUI_PART_CLIENT, r, (uint8_t)(n - 1 - k));
    }
}

void gui_enter(Framebuffer *fb, GuiExposeFn expose_fn)
{
    gui.active = true;
    gui.fb = fb;
    gui.expose = expose_fn;
    gui.stack[0] = (Window){
        .id = GUI_ROOT,
        .rect = { 0, 0, (uint16_t)fb->width, (uint16_t)fb->height },
        .background = GUI_ROOT_BACKGROUND,
    };
    gui.count = 1;
    gui.has_target = true;
    gui.target_window = GUI_ROOT;
    gui.target_part = GUI_PART_CLIENT;
    printf("gui: GUI mode %dx%d, root created\n", fb->width, fb->height);
    visible(0, on_screen(gui.stack[0].rect), &gui.exposed);
    expose(0, &gui.exposed);
    update_clip();
}

void gui_leave(void)
{
    if (!gui.active)
        return;
    gui.active = false;
    gui.has_target = false;
    gui.count = 0;
    fb_clip_none(gui.fb);
    printf("gui: left GUI mode, windows destroyed\n");
}

bool gui_active(void)
{
    return gui.active;
}

bool gui_create(const GuiWindowSpec *spec)
{
    if (spec->id == GUI_ROOT || find(spec->id) >= 0) {
        fprintf(stderr, "gui: create window %u dropped: %s\n", spec->id,
                spec->id == GUI_ROOT ? "0 is the root" : "the id is in use");
        return false;
    }
    if (gui.count == FORTUNA_GUI_MAX_WINDOWS) {
        fprintf(stderr, "gui: create window %u dropped: the table is full (%d windows)\n",
                spec->id, FORTUNA_GUI_MAX_WINDOWS);
        return false;
    }
    // On top of its layer: popups at the very top, normal windows below
    // the first popup.
    int at = gui.count;
    if (!(spec->flags & GUI_FLAG_POPUP))
        while (at > 1 && (gui.stack[at - 1].flags & GUI_FLAG_POPUP))
            at--;
    for (int i = gui.count; i > at; i--)
        gui.stack[i] = gui.stack[i - 1];
    gui.stack[at] = (Window){ spec->id, spec->rect, spec->background, spec->flags };
    gui.count++;
    printf("gui: window %u created at %d,%d %ux%u%s\n", spec->id, spec->rect.x, spec->rect.y,
           spec->rect.w, spec->rect.h, spec->flags & GUI_FLAG_POPUP ? " (popup)" : "");

    visible(at, on_screen(spec->rect), &gui.exposed);
    expose(at, &gui.exposed);
    update_clip();
    return true;
}

bool gui_destroy(uint16_t id)
{
    int at = find(id);
    if (id == GUI_ROOT || at < 0) {
        fprintf(stderr, "gui: destroy window %u dropped: %s\n", id,
                id == GUI_ROOT ? "the root stays" : "no such window");
        return false;
    }
    FbRect gone = on_screen(gui.stack[at].rect);
    for (int i = at; i + 1 < gui.count; i++)
        gui.stack[i] = gui.stack[i + 1];
    gui.count--;
    printf("gui: window %u destroyed\n", id);
    if (gui.has_target && gui.target_window == id) {
        gui.has_target = false;
        fprintf(stderr, "gui: window %u was the target; no target now\n", id);
    }

    // The windows that were below it, topmost first, get what it uncovers.
    for (int i = at - 1; i >= 0; i--) {
        visible(i, gone, &gui.exposed);
        expose(i, &gui.exposed);
    }
    update_clip();
    return true;
}

int gui_window_ids(uint16_t *ids, int max)
{
    int n = gui.count < max ? gui.count : max;
    for (int i = 0; i < n; i++)
        ids[i] = gui.stack[i].id;
    return n;
}

GuiRect gui_part_area(uint16_t window, GuiPart part)
{
    int i = find(window);
    if (i < 0 || part != GUI_PART_CLIENT)
        return (GuiRect){};
    return (GuiRect){ 0, 0, gui.stack[i].rect.w, gui.stack[i].rect.h };
}

bool gui_set_target(uint16_t window, GuiPart part)
{
    gui.has_target = false;
    if (part != GUI_PART_CLIENT && part != GUI_PART_FRAME) {
        fprintf(stderr, "gui: set target on window %u: unknown part %d, no target now\n", window,
                (int)part);
    } else if (find(window) < 0) {
        fprintf(stderr, "gui: set target: no window %u, no target now\n", window);
    } else {
        gui.has_target = true;
        gui.target_window = window;
        gui.target_part = part;
    }
    update_clip();
    return gui.has_target;
}

bool gui_has_target(void)
{
    return gui.has_target;
}

bool gui_target_visible(void)
{
    return gui.has_target && gui.target_region.count > 0;
}
