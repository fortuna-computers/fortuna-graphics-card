#include "gui_commands.h"

#include "bytes.h"
#include "events.h"
#include "frames.h"
#include "gui/windows.h"
#include "gui/zones.h"
#include "input_events.h"

#include <stdio.h>

static_assert((int)EVENT_PART_CLIENT == (int)GUI_PART_CLIENT
                  && (int)EVENT_PART_FRAME == (int)GUI_PART_FRAME,
              "event parts and window parts share their numbers");

static_assert(EVENT_EXPOSE_SIZE == 14, "Expose: type, flags, window, part, x, y, w, h, count");

// Expose (type 5): window, part, x, y, width, height, count.
static void push_expose(uint16_t window, GuiPart part, GuiRect area, uint8_t count)
{
    uint8_t e[EVENT_EXPOSE_SIZE] = { EVENT_EXPOSE, event_flags(false, 0) };
    put_u16(&e[2], window);
    e[4] = (uint8_t)part;
    put_u16(&e[5], (uint16_t)area.x);
    put_u16(&e[7], (uint16_t)area.y);
    put_u16(&e[9], area.w);
    put_u16(&e[11], area.h);
    e[13] = count;
    event_push(e, sizeof e);
}

// An Expose is never lost (gui.md). One window's exposures come in a row,
// the first announcing how many (count + 1). If the queue can't take them
// all without dropping other Exposes, every window's queued Exposes are
// replaced by one Expose of each whole part, and so are the new ones: at
// most two per window, so they always fit.
static struct {
    int left;      // exposures of the current window still to come
    bool whole;    // this batch was replaced by whole parts
} batch;

static void push_whole_parts(uint16_t window)
{
    GuiRect parts[2] = { gui_part_area(window, GUI_PART_CLIENT),
                         gui_part_area(window, GUI_PART_FRAME) };
    int n = 0;
    for (int p = 0; p < 2; p++)
        n += parts[p].w > 0 && parts[p].h > 0;
    for (int p = 0; p < 2; p++)
        if (parts[p].w > 0 && parts[p].h > 0)
            push_expose(window, (GuiPart)p, parts[p], (uint8_t)--n);
}

static void collapse_exposes(uint16_t exposed)
{
    static_assert(FORTUNA_EVENT_QUEUE_BYTES >= FORTUNA_GUI_MAX_WINDOWS * 2 * (1 + EVENT_EXPOSE_SIZE),
                  "the event queue must hold two whole-part Exposes per window");
    uint16_t ids[FORTUNA_GUI_MAX_WINDOWS];
    int n = gui_window_ids(ids, FORTUNA_GUI_MAX_WINDOWS);
    for (int i = 0; i < n; i++)
        if (events_drop_exposes(ids[i]) > 0 && ids[i] != exposed)
            push_whole_parts(ids[i]);
    events_drop_exposes(exposed);
    push_whole_parts(exposed);
}

static void send_expose(uint16_t window, GuiPart part, GuiRect area, uint8_t count)
{
    if (batch.left == 0) {
        batch.left = count + 1;
        batch.whole = events_room() < (size_t)batch.left * (1 + EVENT_EXPOSE_SIZE);
        if (batch.whole) {
            fprintf(stderr, "comm: event queue too full for %d Exposes of window %u; "
                            "queued Exposes become whole parts\n", batch.left, window);
            collapse_exposes(window);
        }
    }
    batch.left--;
    if (!batch.whole)
        push_expose(window, part, area, count);
}

// Configured (type 6): window, x, y, width, height. Comes before the
// window's Exposes, so a host knows the size it paints for.
void gui_commands_send_configured(uint16_t window, GuiRect rect)
{
    uint8_t e[EVENT_CONFIGURED_SIZE] = { EVENT_CONFIGURED, event_flags(false, 0) };
    put_u16(&e[2], window);
    put_u16(&e[4], (uint16_t)rect.x);
    put_u16(&e[6], (uint16_t)rect.y);
    put_u16(&e[8], rect.w);
    put_u16(&e[10], rect.h);
    event_push(e, sizeof e);
}

// Focus changed (type 9): the new focus, the previous one.
static void send_focus(uint16_t window, uint16_t previous)
{
    uint8_t e[EVENT_FOCUS_CHANGED_SIZE] = { EVENT_FOCUS_CHANGED, event_flags(false, 0) };
    put_u16(&e[2], window);
    put_u16(&e[4], previous);
    event_push(e, sizeof e);
}

void gui_commands_enter(Framebuffer *fb)
{
    batch.left = 0;
    input_events_forget_windows();
    gui_enter(fb, &(GuiReports){ send_expose, gui_commands_send_configured, send_focus });
}

// Insets in the protocol's order: top, left, bottom, right.
static GuiInsets get_insets(const uint8_t *p)
{
    return (GuiInsets){ get_u16(&p[0]), get_u16(&p[2]), get_u16(&p[4]), get_u16(&p[6]) };
}

// 0x90: id, x, y, width, height, background, flags, insets top, left,
// bottom, right.
void cmd_create_window(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    GuiWindowSpec spec = {
        .id = get_u16(&params[0]),
        .rect = { get_i16(&params[2]), get_i16(&params[4]), get_u16(&params[6]),
                  get_u16(&params[8]) },
        .background = params[10],
        .flags = params[11],
    };
    spec.insets = get_insets(&params[12]);
    bool has_insets = (spec.insets.top | spec.insets.left | spec.insets.bottom
                       | spec.insets.right) != 0;
    const char *why = nullptr;
    if (!gui_active())
        why = "not in GUI mode";
    else if (spec.flags & ~(GUI_FLAG_POPUP | GUI_FLAG_MOTION))
        why = "reserved flag bits set";
    else if ((spec.rect.w == 0) != (spec.rect.h == 0))
        why = "only one of width and height is 0";
    else if ((spec.flags & GUI_FLAG_POPUP) && has_insets)
        why = "a popup has no frame (insets must be 0)";
    if (why != nullptr) {
        fprintf(stderr, "comm: create window %u dropped: %s\n", spec.id, why);
        return;
    }
    gui_create(&spec);
}

// 0x91: id. The window's events still queued go with it.
void cmd_destroy_window(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(params);
    if (!gui_active()) {
        fprintf(stderr, "comm: destroy window %u dropped: not in GUI mode\n", window);
        return;
    }
    if (gui_destroy(window))
        events_drop_window(window);
}

// 0x92: id, x, y, width, height. Always the geometry given (no placement,
// no default size), so the card sends no "configured" back.
void cmd_configure_window(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(&params[0]);
    GuiRect rect = { get_i16(&params[2]), get_i16(&params[4]), get_u16(&params[6]),
                     get_u16(&params[8]) };
    const char *why = !gui_active()               ? "not in GUI mode"
                      : rect.w == 0 || rect.h == 0 ? "width and height must not be 0"
                                                   : nullptr;
    if (why != nullptr) {
        fprintf(stderr, "comm: configure window %u dropped: %s\n", window, why);
        return;
    }
    gui_configure(window, rect);
}

// 0x95: id, insets top, left, bottom, right. The whole window is exposed
// again.
void cmd_set_insets(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(params);
    if (!gui_active()) {
        fprintf(stderr, "comm: set insets (window %u) dropped: not in GUI mode\n", window);
        return;
    }
    gui_set_insets(window, get_insets(&params[2]));
}

// 0x94: window, part. Outside GUI mode there are no windows to target.
void cmd_set_target(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(params);
    if (!gui_active()) {
        fprintf(stderr, "comm: set target (window %u) dropped: not in GUI mode\n", window);
        return;
    }
    gui_set_target(window, (GuiPart)params[2]);
}

// 0x93: id. Raises the window too; "focus changed" when the focus moves.
void cmd_set_focus(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(params);
    if (!gui_active()) {
        fprintf(stderr, "comm: set focus (window %u) dropped: not in GUI mode\n", window);
        return;
    }
    gui_set_focus(window);
}

// 0x96: id, on. In GUI mode any window; in graphics mode only window 0,
// the screen.
void cmd_motion_events(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(params);
    bool on = params[2] != 0;
    if (gui_active()) {
        gui_set_motion(window, on);
    } else if (window != 0) {
        fprintf(stderr, "comm: motion events for window %u dropped: no windows outside GUI "
                        "mode\n", window);
    } else {
        input_events_set_motion(on);
    }
}

// 0x97: set, count, then each zone: x1, y1, x2, y2, action. The zones are
// collected as they arrive (a stream, so a count past the maximum is still
// read whole) and the set is replaced at the end, when all are known good.
enum { ZONE_BYTES = 9 };

static struct {
    uint8_t set;
    uint8_t count;
    uint8_t bytes[FORTUNA_GUI_MAX_ZONES * ZONE_BYTES];
    size_t received;
} zone_set;

void cmd_define_zone_set(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    zone_set.set = params[0];
    zone_set.count = params[1];
    zone_set.received = 0;
}

uint32_t cmd_define_zone_set_len(const uint8_t *params)
{
    return (uint32_t)params[1] * ZONE_BYTES;
}

void cmd_define_zone_set_data(Framebuffer *fb, const uint8_t *data, size_t n)
{
    (void)fb;
    for (size_t i = 0; i < n; i++, zone_set.received++)
        if (zone_set.received < sizeof zone_set.bytes)
            zone_set.bytes[zone_set.received] = data[i];
}

void cmd_define_zone_set_end(Framebuffer *fb)
{
    (void)fb;
    if (!gui_active()) {
        fprintf(stderr, "comm: define zone set %u dropped: not in GUI mode\n", zone_set.set);
        return;
    }
    GuiZone zones[FORTUNA_GUI_MAX_ZONES];
    int count = zone_set.count;
    for (int i = 0; i < count && i < FORTUNA_GUI_MAX_ZONES; i++) {
        const uint8_t *z = &zone_set.bytes[i * ZONE_BYTES];
        zones[i] = (GuiZone){ get_i16(&z[0]), get_i16(&z[2]), get_i16(&z[4]), get_i16(&z[6]),
                              z[8] };
    }
    gui_zones_define(zone_set.set, zones, count);   // checks count, set and actions
}

// 0x98: id, set (255: none).
void cmd_window_zone_set(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(params);
    if (!gui_active()) {
        fprintf(stderr, "comm: window zone set (window %u) dropped: not in GUI mode\n", window);
        return;
    }
    gui_set_zone_set(window, params[2]);
}

// 0x99: id, color (255 = none). Only later fills use it.
void cmd_set_background(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(params);
    if (!gui_active()) {
        fprintf(stderr, "comm: set background (window %u) dropped: not in GUI mode\n", window);
        return;
    }
    gui_set_background(window, params[2]);
}

// 0x9A: x, y (signed), width, height, in the target part's coordinates.
// Graphics mode has no target: the screen is window 0's client area, so
// the rectangle clips the framebuffer directly (until the next mode switch).
void cmd_set_clip(Framebuffer *fb, const uint8_t *params)
{
    GuiRect clip = { get_i16(&params[0]), get_i16(&params[2]), get_u16(&params[4]),
                     get_u16(&params[6]) };
    if (gui_active()) {
        gui_set_clip(clip);
        return;
    }
    // On screen only, so the box's edges fit in 16 bits.
    int left = clip.x < 0 ? 0 : clip.x, top = clip.y < 0 ? 0 : clip.y;
    int right = clip.x + clip.w, bottom = clip.y + clip.h;
    right = right > fb->width ? fb->width : right;
    bottom = bottom > fb->height ? fb->height : bottom;
    FbRect box = { 0, 0, 0, 0 };
    if (left < right && top < bottom)
        box = (FbRect){ (int16_t)left, (int16_t)top, (int16_t)right, (int16_t)bottom };
    fb_set_clip(fb, 0, 0, &box, 1);   // one box: kept as the view, not by pointer
}

// 0x9B: id, on. Taken from the image and font memory; when it doesn't fit
// the window stays as it was (logged).
void cmd_double_buffer(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(params);
    if (!gui_active()) {
        fprintf(stderr, "comm: double buffer (window %u) dropped: not in GUI mode\n", window);
        return;
    }
    gui_set_double_buffer(window, params[2] != 0);
}

// 0x9C: id. Waits for the VSync like 0x2C; the flip and copy come after it
// (frames.c). An unknown window waits for nothing.
void cmd_swap_window(Framebuffer *fb, const uint8_t *params)
{
    uint16_t window = get_u16(params);
    const char *why = !gui_active()                ? "not in GUI mode"
                      : !gui_window_exists(window) ? "no such window"
                                                   : nullptr;
    if (why != nullptr) {
        fprintf(stderr, "comm: swap window %u dropped: %s\n", window, why);
        return;
    }
    frames_swap(fb, true, window);
}

// 0x9D: id, on. In GUI mode any window; in graphics mode only window 0,
// the screen (its 0x2C swaps), as with motion events.
void cmd_frame_events(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint16_t window = get_u16(params);
    bool on = params[2] != 0;
    if (gui_active()) {
        gui_set_frame_events(window, on);
    } else if (window != 0) {
        fprintf(stderr, "comm: frame events for window %u dropped: no windows outside GUI "
                        "mode\n", window);
    } else {
        frames_set_graphics_events(on);
        printf("comm: frame events %s\n", on ? "on" : "off");
    }
}
