#include "windows.h"

#include "region.h"
#include "zones.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A window: its outer rectangle (frame included) and the insets that split
// it into frame and client area.
typedef struct {
    uint16_t id;
    GuiRect rect;         // outer rectangle on screen
    uint8_t background;
    uint8_t flags;
    GuiInsets insets;
    uint8_t zone_set;     // GUI_ZONE_SET_NONE: no zones
} Window;

static struct {
    bool active;
    Framebuffer *fb;
    GuiReports report;
    int cascade;            // where the next placed window's corner goes (x = y)
    // Bottom to top: the root, normal windows, then popups.
    Window stack[FORTUNA_GUI_MAX_WINDOWS];
    int count;
    bool has_target;
    uint16_t target_window;
    GuiPart target_part;
    bool has_clip;          // the host's clip rectangle (gui_set_clip) on the target
    GuiRect clip;           // in the target part's coordinates
    uint16_t focus;
    Region target_region;   // the target part's visible region, the fb's clip
    Region exposed[2];      // scratch: what a change shows of one window, per part
    Region before, copied;  // scratch: what a moved window showed, and kept (configure)
} gui;

static int max_int(int a, int b) { return a > b ? a : b; }
static int min_int(int a, int b) { return a < b ? a : b; }

// The part of a rectangle that is on screen.
static FbRect on_screen(int x, int y, int w, int h)
{
    FbRect box = {
        (int16_t)max_int(x, 0), (int16_t)max_int(y, 0),
        (int16_t)min_int(x + w, gui.fb->width), (int16_t)min_int(y + h, gui.fb->height),
    };
    return rect_empty(box) ? (FbRect){} : box;
}

static FbRect window_box(const Window *w)
{
    return on_screen(w->rect.x, w->rect.y, w->rect.w, w->rect.h);
}

static bool has_frame(const Window *w)
{
    return (w->insets.top | w->insets.left | w->insets.bottom | w->insets.right) != 0;
}

// The client area's size; 0 by 0 when the insets leave no room.
static GuiRect client_size(const Window *w)
{
    int cw = w->rect.w - w->insets.left - w->insets.right;
    int ch = w->rect.h - w->insets.top - w->insets.bottom;
    if (cw <= 0 || ch <= 0)
        return (GuiRect){};
    return (GuiRect){ 0, 0, (uint16_t)cw, (uint16_t)ch };
}

static FbRect client_box(const Window *w)
{
    GuiRect size = client_size(w);
    if (size.w == 0)
        return (FbRect){};
    return on_screen(w->rect.x + w->insets.left, w->rect.y + w->insets.top, size.w, size.h);
}

// Where a part's (0, 0) is on screen: the client area's corner or the
// window's outer one.
static void part_origin(const Window *w, GuiPart part, int *x, int *y)
{
    *x = w->rect.x + (part == GUI_PART_CLIENT ? w->insets.left : 0);
    *y = w->rect.y + (part == GUI_PART_CLIENT ? w->insets.top : 0);
}

static int find(uint16_t id)
{
    for (int i = 0; i < gui.count; i++)
        if (gui.stack[i].id == id)
            return i;
    return -1;
}

// What a part of window i shows of `within` (screen): the part minus every
// window above. The frame is the window minus its client area.
static void visible(int i, GuiPart part, FbRect within, Region *out)
{
    const Window *w = &gui.stack[i];
    FbRect client = client_box(w);
    if (part == GUI_PART_CLIENT) {
        region_set(out, rect_intersect(client, within));
    } else {
        region_set(out, has_frame(w) ? rect_intersect(window_box(w), within) : (FbRect){});
        if (out->count > 0 && !rect_empty(client))
            region_subtract(out, client);   // a box minus a box inside it: 4 pieces at most
    }
    for (int j = i + 1; j < gui.count && out->count > 0; j++)
        if (!region_subtract(out, window_box(&gui.stack[j])))
            fprintf(stderr, "gui: window %u shows in too many pieces; some of it stays blank\n",
                    w->id);
}

// The target part's visible region, within the host's clip rectangle if it
// set one, becomes the framebuffer's clip, with the part's origin. Called
// whenever the windows, the target or the clip rectangle change.
static void update_clip(void)
{
    int i = gui.has_target ? find(gui.target_window) : -1;
    if (i < 0) {
        gui.target_region.count = 0;
        fb_set_clip(gui.fb, 0, 0, gui.target_region.boxes, 0);
        return;
    }
    const Window *w = &gui.stack[i];
    int x, y;
    part_origin(w, gui.target_part, &x, &y);
    FbRect within = window_box(w);
    if (gui.has_clip)
        within = rect_intersect(within, on_screen(x + gui.clip.x, y + gui.clip.y, gui.clip.w,
                                                  gui.clip.h));
    visible(i, gui.target_part, within, &gui.target_region);
    fb_set_clip(gui.fb, (int16_t)x, (int16_t)y, gui.target_region.boxes,
                gui.target_region.count);
}

static void fill(const Region *area, uint8_t color)
{
    for (int k = 0; k < area->count; k++) {
        const FbRect *b = &area->boxes[k];
        fb_fill_rect(gui.fb, b->left, b->top, (uint16_t)(b->right - b->left),
                     (uint16_t)(b->bottom - b->top), color);
    }
}

// How many Exposes a part's exposed area takes: one per box, or one around
// them all past GUI_EXPOSE_RECTS.
static int expose_count(const Region *area)
{
    return area->count > GUI_EXPOSE_RECTS ? 1 : area->count;
}

// Window i shows what it has of `within` (screen) again, except `kept`
// (screen; null: nothing), which still holds its pixels: fill it with the
// background, then report it, client area first, then frame, each in its
// part's coordinates; the count runs down over both parts.
static void expose(int i, FbRect within, const Region *kept)
{
    const Window *w = &gui.stack[i];
    Region *parts = gui.exposed;
    visible(i, GUI_PART_CLIENT, within, &parts[GUI_PART_CLIENT]);
    visible(i, GUI_PART_FRAME, within, &parts[GUI_PART_FRAME]);
    for (int p = GUI_PART_CLIENT; p <= GUI_PART_FRAME && kept != nullptr; p++)
        for (int k = 0; k < kept->count && parts[p].count > 0; k++)
            if (!region_subtract(&parts[p], kept->boxes[k]))
                fprintf(stderr, "gui: window %u's exposed area has too many pieces; "
                                "some of it stays blank\n", w->id);
    int left = expose_count(&parts[GUI_PART_CLIENT]) + expose_count(&parts[GUI_PART_FRAME]);
    if (left == 0)
        return;
    if (w->background != GUI_BACKGROUND_NONE) {
        fb_clip_none(gui.fb);
        fill(&parts[GUI_PART_CLIENT], w->background);
        fill(&parts[GUI_PART_FRAME], w->background);
    }
    for (int p = GUI_PART_CLIENT; p <= GUI_PART_FRAME; p++) {
        const Region *area = &parts[p];
        int ox, oy;
        part_origin(w, (GuiPart)p, &ox, &oy);
        FbRect whole = region_bounds(area);
        bool merged = area->count > GUI_EXPOSE_RECTS;
        for (int k = 0; k < expose_count(area); k++) {
            const FbRect *b = merged ? &whole : &area->boxes[k];
            GuiRect r = { (int16_t)(b->left - ox), (int16_t)(b->top - oy),
                          (uint16_t)(b->right - b->left), (uint16_t)(b->bottom - b->top) };
            gui.report.expose(w->id, (GuiPart)p, r, (uint8_t)--left);
        }
    }
}

void gui_enter(Framebuffer *fb, const GuiReports *reports)
{
    gui.active = true;
    gui.fb = fb;
    gui.report = *reports;
    gui.cascade = FORTUNA_GUI_CASCADE_STEP;
    gui_zones_clear();
    gui.stack[0] = (Window){
        .id = GUI_ROOT,
        .rect = { 0, 0, (uint16_t)fb->width, (uint16_t)fb->height },
        .background = GUI_ROOT_BACKGROUND,
        .zone_set = GUI_ZONE_SET_NONE,
    };
    gui.count = 1;
    gui.has_target = true;
    gui.target_window = GUI_ROOT;
    gui.target_part = GUI_PART_CLIENT;
    gui.has_clip = false;
    gui.focus = GUI_ROOT;
    printf("gui: GUI mode %dx%d, root created\n", fb->width, fb->height);
    expose(0, window_box(&gui.stack[0]), nullptr);
    update_clip();
}

void gui_leave(void)
{
    if (!gui.active)
        return;
    gui.active = false;
    gui.has_target = false;
    gui.has_clip = false;
    gui.count = 0;
    fb_clip_none(gui.fb);
    printf("gui: left GUI mode, windows destroyed\n");
}

bool gui_active(void)
{
    return gui.active;
}

static bool is_popup(const Window *w)
{
    return (w->flags & GUI_FLAG_POPUP) != 0;
}

// The topmost window that isn't a popup: the root when there is no other.
static uint16_t topmost_normal(void)
{
    int i = gui.count - 1;
    while (i > 0 && is_popup(&gui.stack[i]))
        i--;
    return gui.stack[i].id;
}

static void change_focus(uint16_t id)
{
    if (gui.focus == id)
        return;
    uint16_t previous = gui.focus;
    gui.focus = id;
    printf("gui: focus on window %u (was %u)\n", id, previous);
    gui.report.focus(id, previous);
}

// The default size and the cascade (gui_create). A window too large to fit
// even at the cascade's start goes there anyway and runs off the screen.
static GuiRect place(GuiRect rect)
{
    if (rect.w == 0 && rect.h == 0)
        rect = (GuiRect){ rect.x, rect.y, (uint16_t)(gui.fb->width / 2),
                          (uint16_t)(gui.fb->height / 2) };
    if (rect.x == GUI_PLACE_AUTO && rect.y == GUI_PLACE_AUTO) {
        int at = gui.cascade;
        if (at + rect.w > gui.fb->width || at + rect.h > gui.fb->height)
            at = FORTUNA_GUI_CASCADE_STEP;
        rect.x = rect.y = (int16_t)at;
        gui.cascade = at + FORTUNA_GUI_CASCADE_STEP;
    }
    return rect;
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
        while (at > 1 && is_popup(&gui.stack[at - 1]))
            at--;
    for (int i = gui.count; i > at; i--)
        gui.stack[i] = gui.stack[i - 1];
    GuiRect rect = place(spec->rect);
    gui.stack[at] = (Window){ spec->id, rect, spec->background, spec->flags, spec->insets,
                              spec->flags & GUI_FLAG_POPUP ? GUI_ZONE_SET_NONE : 0 };
    gui.count++;
    const GuiInsets *in = &spec->insets;
    bool chosen = memcmp(&rect, &spec->rect, sizeof rect) != 0;
    printf("gui: window %u created at %d,%d %ux%u%s, insets %u,%u,%u,%u%s\n", spec->id, rect.x,
           rect.y, rect.w, rect.h, chosen ? " (chosen by the card)" : "", in->top, in->left,
           in->bottom, in->right, spec->flags & GUI_FLAG_POPUP ? " (popup)" : "");
    if (chosen)
        gui.report.configured(spec->id, rect);

    expose(at, window_box(&gui.stack[at]), nullptr);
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
    FbRect gone = window_box(&gui.stack[at]);
    for (int i = at; i + 1 < gui.count; i++)
        gui.stack[i] = gui.stack[i + 1];
    gui.count--;
    printf("gui: window %u destroyed\n", id);
    if (gui.has_target && gui.target_window == id) {
        gui.has_target = false;
        gui.has_clip = false;
        fprintf(stderr, "gui: window %u was the target; no target now\n", id);
    }
    if (gui.focus == id)
        change_focus(topmost_normal());

    // The windows that were below it, topmost first, get what it uncovers.
    for (int i = at - 1; i >= 0; i--)
        expose(i, gone, nullptr);
    update_clip();
    return true;
}

bool gui_set_insets(uint16_t id, GuiInsets insets)
{
    int at = find(id);
    const char *why = id == GUI_ROOT ? "the root has no frame"
                      : at < 0       ? "no such window"
                      : is_popup(&gui.stack[at]) ? "a popup has no frame"
                                                               : nullptr;
    if (why != nullptr) {
        fprintf(stderr, "gui: set insets on window %u dropped: %s\n", id, why);
        return false;
    }
    Window *w = &gui.stack[at];
    if (memcmp(&w->insets, &insets, sizeof insets) == 0) {
        printf("gui: window %u: insets %u,%u,%u,%u again, nothing to do\n", id, insets.top,
               insets.left, insets.bottom, insets.right);
        return true;
    }
    w->insets = insets;
    printf("gui: window %u: insets %u,%u,%u,%u, exposed again\n", id, insets.top, insets.left,
           insets.bottom, insets.right);
    expose(at, window_box(w), nullptr);
    update_clip();
    return true;
}

static FbRect shifted(FbRect r, int dx, int dy)
{
    return (FbRect){ (int16_t)(r.left + dx), (int16_t)(r.top + dy), (int16_t)(r.right + dx),
                     (int16_t)(r.bottom + dy) };
}

// A move of window i by (dx, dy), its rectangle already changed: copies
// what showed of it before and still shows after, and returns that area at
// its new place in `copied` (what keeps its pixels). `before` is what the
// window showed at its old place.
static void copy_moved(int i, const Region *before, int dx, int dy, Region *copied)
{
    static_assert((int)GUI_REGION_BOXES <= (int)FB_COPY_MAX_RECTS, "a region fits one copy");
    copied->count = 0;
    if (abs(dx) >= gui.fb->width || abs(dy) >= gui.fb->height)
        return;   // nothing it showed can still show
    // Sources whose destination is on screen and not under a window above.
    FbRect screen = { 0, 0, gui.fb->width, gui.fb->height };
    FbRect reach = shifted(screen, -dx, -dy);
    for (int k = 0; k < before->count; k++) {
        FbRect b = rect_intersect(before->boxes[k], reach);
        if (!rect_empty(b))
            copied->boxes[copied->count++] = b;
    }
    for (int j = i + 1; j < gui.count && copied->count > 0; j++)
        if (!region_subtract(copied, shifted(window_box(&gui.stack[j]), -dx, -dy)))
            fprintf(stderr, "gui: window %u's move copies too many pieces; "
                            "the rest is exposed\n", gui.stack[i].id);
    fb_clip_none(gui.fb);
    if (!fb_copy_rects(gui.fb, copied->boxes, copied->count, (int16_t)dx, (int16_t)dy))
        copied->count = 0;   // nothing kept: the whole window is exposed
    for (int k = 0; k < copied->count; k++)
        copied->boxes[k] = shifted(copied->boxes[k], dx, dy);
}

bool gui_configure(uint16_t id, GuiRect rect)
{
    int at = find(id);
    if (id == GUI_ROOT || at < 0) {
        fprintf(stderr, "gui: configure window %u dropped: %s\n", id,
                id == GUI_ROOT ? "the root stays as it is" : "no such window");
        return false;
    }
    Window *w = &gui.stack[at];
    GuiRect old = w->rect;
    if (memcmp(&old, &rect, sizeof rect) == 0) {
        printf("gui: window %u: configure to %d,%d %ux%u again, nothing to do\n", id, rect.x,
               rect.y, rect.w, rect.h);
        return true;
    }
    FbRect gone = window_box(w);
    Region *before = &gui.before, *copied = &gui.copied;
    bool moved_only = old.w == rect.w && old.h == rect.h;
    if (moved_only) {
        region_set(before, gone);
        for (int j = at + 1; j < gui.count && before->count > 0; j++)
            region_subtract(before, window_box(&gui.stack[j]));
    }
    w->rect = rect;
    if (moved_only) {
        copy_moved(at, before, rect.x - old.x, rect.y - old.y, copied);
        printf("gui: window %u moved to %d,%d (%d pieces copied)\n", id, rect.x, rect.y,
               copied->count);
    } else {
        printf("gui: window %u configured to %d,%d %ux%u, exposed again\n", id, rect.x, rect.y,
               rect.w, rect.h);
    }

    // The window first (a move: only what it didn't bring along), then the
    // windows below, topmost first, get what it uncovered.
    expose(at, window_box(w), moved_only ? copied : nullptr);
    for (int i = at - 1; i >= 0; i--)
        expose(i, gone, nullptr);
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
    if (i < 0)
        return (GuiRect){};
    const Window *w = &gui.stack[i];
    if (part == GUI_PART_CLIENT)
        return client_size(w);
    if (part == GUI_PART_FRAME && has_frame(w))
        return (GuiRect){ 0, 0, w->rect.w, w->rect.h };
    return (GuiRect){};
}

bool gui_set_target(uint16_t window, GuiPart part)
{
    gui.has_target = false;
    gui.has_clip = false;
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

bool gui_set_clip(GuiRect clip)
{
    if (!gui.has_target) {
        fprintf(stderr, "gui: set clip (%d, %d, %ux%u) dropped: no target\n", clip.x, clip.y,
                clip.w, clip.h);
        return false;
    }
    gui.has_clip = true;
    gui.clip = clip;
    update_clip();
    return true;
}

bool gui_has_target(void)
{
    return gui.has_target;
}

bool gui_target_visible(void)
{
    return gui.has_target && gui.target_region.count > 0;
}

GuiHit gui_hit(int x, int y)
{
    int i = gui.count - 1;
    while (i > 0 && !rect_contains(window_box(&gui.stack[i]), x, y))
        i--;
    const Window *w = &gui.stack[i];
    GuiPart part = rect_contains(client_box(w), x, y) ? GUI_PART_CLIENT
                   : has_frame(w)                     ? GUI_PART_FRAME
                                                      : GUI_PART_CLIENT;
    int ox, oy;
    part_origin(w, part, &ox, &oy);
    return (GuiHit){ w->id, part, (int16_t)(x - ox), (int16_t)(y - oy) };
}

bool gui_window_rect(uint16_t window, GuiRect *rect)
{
    int i = find(window);
    if (i < 0)
        return false;
    *rect = gui.stack[i].rect;
    return true;
}

// One axis of a client point near an edge: the first frame pixel beyond
// the edge it is within grab pixels of (a side with a frame only), else
// the point as it is.
static int to_edge(int v, int size, uint16_t inset_low, uint16_t inset_high, int grab)
{
    if (v < grab && inset_low > 0)
        return -1;
    if (v >= size - grab && inset_high > 0)
        return size;
    return v;
}

bool gui_edge_zone(GuiHit *hit, GuiZone *zone)
{
    int at = find(hit->window);
    if (at < 0 || hit->part != GUI_PART_CLIENT || FORTUNA_GUI_GRAB_INSIDE == 0)
        return false;
    const Window *w = &gui.stack[at];
    GuiRect c = client_size(w);
    const GuiInsets *in = &w->insets;
    int ex = to_edge(hit->x, c.w, in->left, in->right, FORTUNA_GUI_GRAB_INSIDE);
    int ey = to_edge(hit->y, c.h, in->top, in->bottom, FORTUNA_GUI_GRAB_INSIDE);
    if (ex == hit->x && ey == hit->y)
        return false;
    // A corner first, then either edge alone.
    const int tries[3][2] = { { ex, ey }, { ex, hit->y }, { hit->x, ey } };
    for (int i = 0; i < 3; i++) {
        int fx = tries[i][0] + in->left, fy = tries[i][1] + in->top;
        if ((tries[i][0] != hit->x || tries[i][1] != hit->y)
            && gui_zones_find(w->zone_set, w->rect.w, w->rect.h, fx, fy, zone)) {
            *hit = (GuiHit){ w->id, GUI_PART_FRAME, (int16_t)fx, (int16_t)fy };
            return true;
        }
    }
    return false;
}

bool gui_window_insets(uint16_t window, GuiInsets *insets)
{
    int i = find(window);
    if (i < 0)
        return false;
    *insets = gui.stack[i].insets;
    return true;
}

bool gui_part_origin(uint16_t window, GuiPart part, int *x, int *y)
{
    int i = find(window);
    if (i < 0)
        return false;
    part_origin(&gui.stack[i], part, x, y);
    return true;
}

uint16_t gui_focus(void)
{
    return gui.focus;
}

// Window i goes to the top of its layer (popups: the very top; normal
// windows: below the first popup) and shows what was covered of it.
static void raise_window(int i)
{
    int top = gui.count - 1;
    if (!is_popup(&gui.stack[i]))
        while (top > 0 && is_popup(&gui.stack[top]))
            top--;
    if (i == 0 || i >= top)
        return;   // the root stays at the bottom; already on top
    Region *before = &gui.before;
    region_set(before, window_box(&gui.stack[i]));
    for (int j = i + 1; j < gui.count && before->count > 0; j++)
        region_subtract(before, window_box(&gui.stack[j]));
    Window raised = gui.stack[i];
    for (int j = i; j < top; j++)
        gui.stack[j] = gui.stack[j + 1];
    gui.stack[top] = raised;
    printf("gui: window %u raised\n", raised.id);
    expose(top, window_box(&raised), before);
    update_clip();
}

bool gui_set_focus(uint16_t id)
{
    int at = find(id);
    if (at < 0) {
        fprintf(stderr, "gui: set focus on window %u dropped: no such window\n", id);
        return false;
    }
    change_focus(id);
    raise_window(at);
    return true;
}

void gui_press(uint16_t id)
{
    int at = find(id);
    if (at < 0)
        return;
    if (!is_popup(&gui.stack[at]))
        change_focus(id);
    raise_window(at);
}

bool gui_set_motion(uint16_t id, bool on)
{
    int at = find(id);
    if (at < 0) {
        fprintf(stderr, "gui: motion events for window %u dropped: no such window\n", id);
        return false;
    }
    Window *w = &gui.stack[at];
    w->flags = (uint8_t)(on ? w->flags | GUI_FLAG_MOTION : w->flags & ~GUI_FLAG_MOTION);
    printf("gui: window %u: motion events %s\n", id, on ? "on" : "off");
    return true;
}

bool gui_wants_motion(uint16_t id)
{
    int at = find(id);
    return at >= 0 && (gui.stack[at].flags & GUI_FLAG_MOTION) != 0;
}

bool gui_set_background(uint16_t id, uint8_t color)
{
    int at = find(id);
    if (at < 0) {
        fprintf(stderr, "gui: background %u for window %u dropped: no such window\n", color, id);
        return false;
    }
    Window *w = &gui.stack[at];
    if (w->background == color) {
        printf("gui: window %u: background %u again, nothing to do\n", id, color);
        return true;
    }
    w->background = color;
    printf("gui: window %u: background %u from now on\n", id, color);
    return true;
}

bool gui_set_zone_set(uint16_t id, uint8_t set)
{
    int at = find(id);
    const char *why = at < 0                       ? "no such window"
                      : at == 0                    ? "the root has no zones"
                      : is_popup(&gui.stack[at])   ? "a popup has no zones"
                      : set >= FORTUNA_GUI_ZONE_SETS && set != GUI_ZONE_SET_NONE
                          ? "no such set"
                          : nullptr;
    if (why != nullptr) {
        fprintf(stderr, "gui: zone set %u for window %u dropped: %s\n", set, id, why);
        return false;
    }
    gui.stack[at].zone_set = set;
    printf("gui: window %u uses zone set %u\n", id, set);
    return true;
}

bool gui_frame_zone(uint16_t window, int x, int y, GuiZone *zone)
{
    int at = find(window);
    if (at < 0 || !has_frame(&gui.stack[at]))
        return false;
    const Window *w = &gui.stack[at];
    return gui_zones_find(w->zone_set, w->rect.w, w->rect.h, x, y, zone);
}
