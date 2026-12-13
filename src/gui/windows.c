#include "windows.h"

#include "framebuffer/slot_memory.h"
#include "region.h"
#include "zones.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A double-buffered window's two client-area buffers (gui_set_double_buffer):
// drawing goes to the back one, the screen shows the front one. They live
// in the slot arena, which points at pixels[] to move them (defragment), so
// they are kept in a table of their own: a Window moves in the stack.
typedef struct {
    bool used;
    uint8_t *pixels[2];   // null while the client area is empty
    int front;            // index of the one shown
    uint16_t w, h;        // the client size they were made for
    bool fresh;           // just made: the next exposure reports the whole client area
} WindowBuffers;

// A window: its outer rectangle (frame included) and the insets that split
// it into frame and client area.
typedef struct {
    uint16_t id;
    GuiRect rect;         // outer rectangle on screen
    uint8_t background;
    uint8_t flags;
    GuiInsets insets;
    uint8_t zone_set;     // GUI_ZONE_SET_NONE: no zones
    WindowBuffers *buffers;   // null: single-buffered (drawn on screen)
    bool frame_events;    // "frame shown" after its swaps (gui_set_frame_events)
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
    WindowBuffers buffers[FORTUNA_GUI_MAX_WINDOWS];
    Framebuffer view;       // a back buffer as a framebuffer (gui_target_fb)
    FbRect view_box;        // its clip: the clip rectangle within the client area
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

static void fill_on(Framebuffer *fb, const Region *area, uint8_t color)
{
    for (int k = 0; k < area->count; k++) {
        const FbRect *b = &area->boxes[k];
        fb_fill_rect(fb, b->left, b->top, (uint16_t)(b->right - b->left),
                     (uint16_t)(b->bottom - b->top), color);
    }
}

static void fill(const Region *area, uint8_t color)
{
    fill_on(gui.fb, area, color);
}

// How many Exposes a part's exposed area takes: one per box, or one around
// them all past GUI_EXPOSE_RECTS.
static int expose_count(const Region *area)
{
    return area->count > GUI_EXPOSE_RECTS ? 1 : area->count;
}

// Reports a part's exposed area (screen) in the part's coordinates, *left
// counting down the window's exposures still to come.
static void report(const Window *w, GuiPart part, const Region *area, int *left)
{
    int ox, oy;
    part_origin(w, part, &ox, &oy);
    FbRect whole = region_bounds(area);
    bool merged = area->count > GUI_EXPOSE_RECTS;
    for (int k = 0; k < expose_count(area); k++) {
        const FbRect *b = merged ? &whole : &area->boxes[k];
        GuiRect r = { (int16_t)(b->left - ox), (int16_t)(b->top - oy),
                      (uint16_t)(b->right - b->left), (uint16_t)(b->bottom - b->top) };
        gui.report.expose(w->id, part, r, (uint8_t)--(*left));
    }
}

// ---- Double-buffered windows ---------------------------------------------------

static int stride_of(int width)
{
    return (width + 1) / 2;
}

// A window's buffers, if it has some with pixels (not an empty client area).
static WindowBuffers *buffers_of(const Window *w)
{
    return w->buffers != nullptr && w->buffers->pixels[0] != nullptr ? w->buffers : nullptr;
}

// One of the buffers as a framebuffer of the client's size, no clip.
static Framebuffer *view_of(WindowBuffers *b, int index)
{
    Framebuffer *v = &gui.view;
    v->width = (int16_t)b->w;
    v->height = (int16_t)b->h;
    v->stride = stride_of(b->w);
    v->pixels = b->pixels[index];
    v->buffers[0] = v->pixels;
    v->buffers[1] = nullptr;
    v->resolution = FB_RES_CUSTOM;
    fb_clip_none(v);
    return v;
}

static void free_buffers(WindowBuffers *b)
{
    slot_free((void **)&b->pixels[0]);
    slot_free((void **)&b->pixels[1]);
    b->w = b->h = 0;
}

// (Re)makes both buffers for a client area of `size`, filled with color
// (the window's background, black for none); none for an empty area.
// Returns false, after logging, when they don't fit (none left then).
static bool make_buffers(uint16_t id, WindowBuffers *b, GuiRect size, uint8_t color)
{
    free_buffers(b);
    b->front = 0;
    if (size.w == 0 || size.h == 0)
        return true;
    size_t bytes = (size_t)stride_of(size.w) * size.h;
    if (!slot_alloc((void **)&b->pixels[0], bytes) || !slot_alloc((void **)&b->pixels[1], bytes)) {
        free_buffers(b);
        fprintf(stderr, "gui: window %u: two %ux%u buffers (2 x %zu bytes) don't fit\n", id,
                size.w, size.h, bytes);
        return false;
    }
    b->w = size.w;
    b->h = size.h;
    for (int k = 0; k < 2; k++) {
        memset(b->pixels[k], 0, bytes);
        fb_clear(view_of(b, k), color);
    }
    return true;
}

static uint8_t buffer_color(const Window *w)
{
    return w->background == GUI_BACKGROUND_NONE ? 0 : w->background;
}

// Shows the front buffer in `area` (screen boxes within the client area),
// boxes in the order given.
static void paint_from_front(const Window *w, const Region *area)
{
    const WindowBuffers *b = buffers_of(w);
    if (b == nullptr)
        return;
    int ox, oy;
    part_origin(w, GUI_PART_CLIENT, &ox, &oy);
    FbRect inside = on_screen(ox, oy, b->w, b->h);
    const uint8_t *front = b->pixels[b->front];
    int stride = stride_of(b->w);
    fb_clip_none(gui.fb);
    for (int k = 0; k < area->count; k++) {
        FbRect r = rect_intersect(area->boxes[k], inside);
        for (int y = r.top; y < r.bottom; y++)
            fb_draw_packed(gui.fb, r.left, (int16_t)y, front + (y - oy) * stride, r.left - ox,
                           r.right - r.left, GUI_BACKGROUND_NONE);
    }
}

// Copies what the client area of window i shows into both buffers (turning
// double buffering on: the screen doesn't change).
static void copy_screen_to_buffers(int i)
{
    const Window *w = &gui.stack[i];
    WindowBuffers *b = buffers_of(w);
    if (b == nullptr)
        return;
    int ox, oy;
    part_origin(w, GUI_PART_CLIENT, &ox, &oy);
    Region *shown = &gui.exposed[GUI_PART_CLIENT];
    visible(i, GUI_PART_CLIENT, window_box(w), shown);
    Framebuffer *front = view_of(b, b->front);
    for (int k = 0; k < shown->count; k++) {
        const FbRect *r = &shown->boxes[k];
        for (int y = r->top; y < r->bottom; y++)
            fb_draw_packed(front, (int16_t)(r->left - ox), (int16_t)(y - oy),
                           gui.fb->pixels + y * gui.fb->stride, r->left, r->right - r->left,
                           GUI_BACKGROUND_NONE);
    }
    memcpy(b->pixels[b->front ^ 1], b->pixels[b->front], (size_t)stride_of(b->w) * b->h);
}

// Window i shows what it has of `within` (screen) again, except `kept`
// (screen; null: nothing), which still holds its pixels: fill it with the
// background, then report it, client area first, then frame, each in its
// part's coordinates; the count runs down over both parts. A
// double-buffered client area is painted from its front buffer instead and
// not reported, unless the buffers were just made: then it is reported
// whole, as one area.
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
    WindowBuffers *b = buffers_of(w);
    bool whole_client = b != nullptr && b->fresh;
    if (b != nullptr) {
        paint_from_front(w, &parts[GUI_PART_CLIENT]);
        parts[GUI_PART_CLIENT].count = 0;
        b->fresh = false;
    }
    int left = (whole_client ? 1 : expose_count(&parts[GUI_PART_CLIENT]))
               + expose_count(&parts[GUI_PART_FRAME]);
    if (left == 0)
        return;
    if (w->background != GUI_BACKGROUND_NONE) {
        fb_clip_none(gui.fb);
        fill(&parts[GUI_PART_CLIENT], w->background);
        fill(&parts[GUI_PART_FRAME], w->background);
    }
    if (whole_client) {
        GuiRect r = client_size(w);
        gui.report.expose(w->id, GUI_PART_CLIENT, r, (uint8_t)--left);
    }
    report(w, GUI_PART_CLIENT, &parts[GUI_PART_CLIENT], &left);
    report(w, GUI_PART_FRAME, &parts[GUI_PART_FRAME], &left);
}

// Window i's client area got a new size (configure, insets): double
// buffers are made again at that size, reported whole by the next
// exposure. When they don't fit, the window is single-buffered from now on.
static void resize_buffers(int i)
{
    Window *w = &gui.stack[i];
    WindowBuffers *b = w->buffers;
    GuiRect size = client_size(w);
    if (b == nullptr || (size.w == b->w && size.h == b->h))
        return;
    if (!make_buffers(w->id, b, size, buffer_color(w))) {
        b->used = false;
        w->buffers = nullptr;
        fprintf(stderr, "gui: window %u is single-buffered now\n", w->id);
        return;
    }
    b->fresh = true;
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

// Gives a window's buffers back (destroy, leaving GUI mode, turned off).
static void drop_buffers(Window *w)
{
    if (w->buffers == nullptr)
        return;
    free_buffers(w->buffers);
    w->buffers->used = false;
    w->buffers = nullptr;
}

void gui_leave(void)
{
    if (!gui.active)
        return;
    for (int i = 0; i < gui.count; i++)
        drop_buffers(&gui.stack[i]);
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
    gui.stack[at] = (Window){
        .id = spec->id,
        .rect = rect,
        .background = spec->background,
        .flags = spec->flags,
        .insets = spec->insets,
        .zone_set = spec->flags & GUI_FLAG_POPUP ? GUI_ZONE_SET_NONE : 0,
    };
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
    drop_buffers(&gui.stack[at]);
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
    resize_buffers(at);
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
        resize_buffers(at);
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

// The target's buffers, when it is the client area of a double-buffered
// window (drawing then goes to the back buffer).
static WindowBuffers *target_buffers(void)
{
    if (!gui.has_target || gui.target_part != GUI_PART_CLIENT)
        return nullptr;
    int i = find(gui.target_window);
    return i < 0 ? nullptr : buffers_of(&gui.stack[i]);
}

bool gui_target_visible(void)
{
    return gui.has_target && (gui.target_region.count > 0 || target_buffers() != nullptr);
}

Framebuffer *gui_target_fb(void)
{
    WindowBuffers *b = target_buffers();
    if (b == nullptr)
        return gui.fb;
    Framebuffer *v = view_of(b, b->front ^ 1);
    FbRect all = { 0, 0, (int16_t)b->w, (int16_t)b->h };
    gui.view_box = all;
    if (gui.has_clip) {
        int right = gui.clip.x + gui.clip.w, bottom = gui.clip.y + gui.clip.h;
        FbRect clip = { (int16_t)max_int(gui.clip.x, 0), (int16_t)max_int(gui.clip.y, 0),
                        (int16_t)min_int(right, b->w), (int16_t)min_int(bottom, b->h) };
        gui.view_box = rect_intersect(all, clip);
    }
    fb_set_clip(v, 0, 0, &gui.view_box, rect_empty(gui.view_box) ? 0 : 1);
    return v;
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

// ---- Double buffering, swaps, frame events -------------------------------------

bool gui_set_double_buffer(uint16_t id, bool on)
{
    int at = find(id);
    if (at < 0) {
        fprintf(stderr, "gui: double buffer for window %u dropped: no such window\n", id);
        return false;
    }
    Window *w = &gui.stack[at];
    if (on == (w->buffers != nullptr)) {
        printf("gui: window %u: double buffer already %s\n", id, on ? "on" : "off");
        return true;
    }
    if (!on) {
        drop_buffers(w);
        printf("gui: window %u: double buffer off\n", id);
        update_clip();
        return true;
    }
    WindowBuffers *b = gui.buffers;
    while (b->used)
        b++;   // one per window at most, so there is always a free one
    GuiRect size = client_size(w);
    if (!make_buffers(id, b, size, buffer_color(w))) {
        fprintf(stderr, "gui: window %u stays single-buffered\n", id);
        return false;
    }
    b->used = true;
    w->buffers = b;
    printf("gui: window %u: double buffer on, 2 x %ux%u\n", id, size.w, size.h);
    copy_screen_to_buffers(at);
    b->fresh = true;
    expose(at, client_box(w), nullptr);
    update_clip();
    return true;
}

bool gui_has_double_buffer(uint16_t id)
{
    int at = find(id);
    return at >= 0 && gui.stack[at].buffers != nullptr;
}

bool gui_window_exists(uint16_t id)
{
    return find(id) >= 0;
}

// Boxes by their top edge, so a copy that starts at the VSync stays ahead
// of the video, which sends the screen from the top.
static void sort_by_top(Region *r)
{
    for (int k = 1; k < r->count; k++) {
        FbRect box = r->boxes[k];
        int at = k;
        while (at > 0 && r->boxes[at - 1].top > box.top) {
            r->boxes[at] = r->boxes[at - 1];
            at--;
        }
        r->boxes[at] = box;
    }
}

bool gui_swap_window(uint16_t id)
{
    int at = find(id);
    if (at < 0) {
        fprintf(stderr, "gui: swap window %u dropped: no such window\n", id);
        return false;
    }
    const Window *w = &gui.stack[at];
    WindowBuffers *b = buffers_of(w);
    if (b == nullptr)
        return true;   // single-buffered: the VSync waited for was all
    b->front ^= 1;
    Region *shown = &gui.exposed[GUI_PART_CLIENT];
    visible(at, GUI_PART_CLIENT, window_box(w), shown);
    sort_by_top(shown);
    paint_from_front(w, shown);
    update_clip();
    return true;
}

bool gui_set_frame_events(uint16_t id, bool on)
{
    int at = find(id);
    if (at < 0) {
        fprintf(stderr, "gui: frame events for window %u dropped: no such window\n", id);
        return false;
    }
    gui.stack[at].frame_events = on;
    printf("gui: window %u: frame events %s\n", id, on ? "on" : "off");
    return true;
}

bool gui_wants_frame_events(uint16_t id)
{
    int at = find(id);
    return at >= 0 && gui.stack[at].frame_events;
}

// ---- Scroll ----------------------------------------------------------------------

static int clamp16(int v)
{
    return v < INT16_MIN ? INT16_MIN : v > INT16_MAX ? INT16_MAX : v;
}

// r (left, top, right, bottom, as ints) moved by (dx, dy), clamped to what
// int16 holds: always far beyond the screen, so intersections stay right.
static FbRect moved(int left, int top, int right, int bottom, int dx, int dy)
{
    return (FbRect){ (int16_t)clamp16(left + dx), (int16_t)clamp16(top + dy),
                     (int16_t)clamp16(right + dx), (int16_t)clamp16(bottom + dy) };
}

// Scrolls what `shown` (fb's coordinates, disjoint) holds by (dx, dy) with
// 0x2E's signs: a pixel takes the one dx right and dy below it when that
// one shows too, else gets color. `area` (ints: l, t, r, b) is where the
// contents may come from; a pixel whose source is in it but doesn't show
// (covered, off the screen) can't be known: it is reported to w (when not
// null), in `part`'s coordinates.
static void scroll_shown(Framebuffer *fb, const Region *shown, const int area[4], int dx, int dy,
                         uint8_t color, const Window *w, GuiPart part)
{
    // Destinations whose source shows: shown, and shown once moved back.
    Region *copied = &gui.copied;
    copied->count = 0;
    bool too_many = false;
    for (int a = 0; a < shown->count && !too_many; a++) {
        for (int k = 0; k < shown->count; k++) {
            const FbRect *s = &shown->boxes[k];
            FbRect to = rect_intersect(shown->boxes[a],
                                       moved(s->left, s->top, s->right, s->bottom, -dx, -dy));
            if (rect_empty(to))
                continue;
            if (copied->count == GUI_REGION_BOXES) {
                too_many = true;
                break;
            }
            copied->boxes[copied->count++] = to;
        }
    }
    if (too_many) {
        fprintf(stderr, "gui: scroll copies too many pieces; the whole area is filled\n");
        copied->count = 0;
    }
    static FbRect sources[GUI_REGION_BOXES];   // static: core 0 has a 4 KB stack
    for (int k = 0; k < copied->count; k++) {
        const FbRect *c = &copied->boxes[k];
        sources[k] = moved(c->left, c->top, c->right, c->bottom, dx, dy);
    }
    fb_clip_none(fb);
    if (!fb_copy_rects(fb, sources, copied->count, (int16_t)-dx, (int16_t)-dy))
        copied->count = 0;

    Region *rest = &gui.exposed[GUI_PART_CLIENT];
    *rest = *shown;
    for (int k = 0; k < copied->count && rest->count > 0; k++)
        if (!region_subtract(rest, copied->boxes[k]))
            fprintf(stderr, "gui: scroll leaves too many pieces; some keep old pixels\n");
    fill_on(fb, rest, color);
    if (w == nullptr)
        return;

    Region *lost = &gui.exposed[GUI_PART_FRAME];
    lost->count = 0;
    FbRect from = moved(area[0], area[1], area[2], area[3], -dx, -dy);
    for (int k = 0; k < rest->count; k++) {
        FbRect r = rect_intersect(rest->boxes[k], from);
        if (!rect_empty(r))
            lost->boxes[lost->count++] = r;
    }
    int left = expose_count(lost);
    report(w, part, lost, &left);
}

bool gui_scroll(int dx, int dy, uint8_t color)
{
    int i = gui.has_target ? find(gui.target_window) : -1;
    if (i < 0) {
        fprintf(stderr, "gui: scroll dropped: no target\n");
        return false;
    }
    if (target_buffers() != nullptr) {
        Framebuffer *back = gui_target_fb();   // its clip: the clip rectangle in the client
        Region *shown = &gui.before;
        region_set(shown, gui.view_box);
        const int area[4] = { gui.view_box.left, gui.view_box.top, gui.view_box.right,
                              gui.view_box.bottom };
        scroll_shown(back, shown, area, dx, dy, color, nullptr, GUI_PART_CLIENT);
        return true;
    }
    // On screen: what the part shows within the clip rectangle (the
    // target's region); contents come from the part within that rectangle.
    const Window *w = &gui.stack[i];
    int x, y;
    part_origin(w, gui.target_part, &x, &y);
    GuiRect size = gui_part_area(w->id, gui.target_part);
    int area[4] = { x, y, x + size.w, y + size.h };
    if (gui.has_clip) {
        area[0] = max_int(area[0], x + gui.clip.x);
        area[1] = max_int(area[1], y + gui.clip.y);
        area[2] = min_int(area[2], x + gui.clip.x + gui.clip.w);
        area[3] = min_int(area[3], y + gui.clip.y + gui.clip.h);
    }
    Region *shown = &gui.before;
    *shown = gui.target_region;
    scroll_shown(gui.fb, shown, area, dx, dy, color, w, gui.target_part);
    update_clip();
    return true;
}
