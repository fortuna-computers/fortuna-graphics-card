// API reference, windows: the GUI mode commands (0x90-0x9A) a window
// manager sends. The pictures show windows as the card would place them on
// a screen whose top-left corner is the picture's.
#include "api_doc.h"
#include "api_funcs.h"
#include "fortuna_client.h"
#include "gfx.h"

#include <stdio.h>

enum { FRAME_COLOR = C_BLUE, TITLE_COLOR = C_NAVY };

static void id_field(ApiExample *ex)
{
    api_field(ex, "id", 2);
}

static void rect_fields(ApiExample *ex)
{
    api_field(ex, "x", 2);
    api_field(ex, "y", 2);
    api_field(ex, "width", 2);
    api_field(ex, "height", 2);
}

// A window in the picture: its frame (a title bar the height of the top
// inset) and its client area in `client`.
static void mini_window(Framebuffer *fb, int ox, int oy, int x, int y, int w, int h,
                        FcInsets in, uint8_t title, uint8_t client)
{
    fb_fill_rect(fb, (int16_t)(ox + x), (int16_t)(oy + y), (uint16_t)w, (uint16_t)h, FRAME_COLOR);
    if (in.top > 2)
        fb_fill_rect(fb, (int16_t)(ox + x + 1), (int16_t)(oy + y + 1), (uint16_t)(w - 2),
                     (uint16_t)(in.top - 2), title);
    fb_fill_rect(fb, (int16_t)(ox + x + in.left), (int16_t)(oy + y + in.top),
                 (uint16_t)(w - in.left - in.right), (uint16_t)(h - in.top - in.bottom), client);
}

// ---- Create, destroy, configure ------------------------------------------------

static void create_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const FcWindow win = { .id = 1, .x = 56, .y = 20, .w = 160, .h = 78, .background = C_CYAN,
                           .insets = { .top = 16, .left = 3, .bottom = 3, .right = 3 } };
    ex->len = fc_create_window(ex->bytes, sizeof ex->bytes, &win);
    snprintf(ex->call, sizeof ex->call,
             "fc_create_window(buf, max, &(FcWindow){ .id = %u, .x = %d, .y = %d, .w = %u, "
             ".h = %u, .background = %u, .insets = { %u, %u, %u, %u } });",
             win.id, win.x, win.y, win.w, win.h, win.background, win.insets.top,
             win.insets.left, win.insets.bottom, win.insets.right);
    api_field(ex, "create", 1);
    id_field(ex);
    rect_fields(ex);
    api_field(ex, "bg", 1);
    api_field(ex, "flags", 1);
    api_field(ex, "top", 2);
    api_field(ex, "left", 2);
    api_field(ex, "bottom", 2);
    api_field(ex, "right", 2);
    mini_window(fb, ox, oy, win.x, win.y, win.w, win.h, win.insets, TITLE_COLOR, C_CYAN);
    api_label(fb, ox, oy, win.x + 60, win.y + 1, "frame");
    api_label(fb, ox, oy, win.x + 56, win.y + 40, "client");
    api_mark_point(fb, ox, oy, win.x, win.y, API_LABEL_LEFT);
    api_dimension_h(fb, ox, oy, win.x, win.y + win.h + 8, win.w, "w", API_LABEL_ON);
    api_dimension_v(fb, ox, oy, win.x + win.w + 6, win.y, win.h, "h");
}

const ApiFunc api_fc_create_window = {
    "fc_create_window", 0x90, "Create window",
    "int fc_create_window(uint8_t *buf, size_t max, const FcWindow *window);",
    { "A new window on top of its layer (popups above normal windows); the",
      "card fills it with its background and sends Exposes for what shows.",
      "x = y = FC_PLACE_AUTO lets the card place it, w = h = 0 picks a",
      "default size: a \"configured\" event then tells where." },
    { { "id", "the host's choice, 1-65535 (0 is the root), unused" },
      { "x, y, w, h", "outer rectangle on screen, frame included" },
      { "background", "palette index, or FC_BACKGROUND_NONE" },
      { "flags", "FC_WINDOW_POPUP, FC_WINDOW_MOTION" },
      { "insets", "frame widths: top, left, bottom, right (0 for a popup)" } },
    create_example, true, false, nullptr,
};

static void destroy_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_destroy_window(ex->bytes, sizeof ex->bytes, 1);
    snprintf(ex->call, sizeof ex->call, "fc_destroy_window(buf, max, 1);");
    api_field(ex, "destroy", 1);
    id_field(ex);
}

const ApiFunc api_fc_destroy_window = {
    "fc_destroy_window", 0x91, "Destroy window",
    "int fc_destroy_window(uint8_t *buf, size_t max, uint16_t id);",
    { "The window disappears; its events still queued are dropped, and the",
      "windows it uncovers get Exposes. Don't reuse its id right away:",
      "events for it may still be on their way." },
    { { "id", "the window" } },
    destroy_example, false, false, nullptr,
};

static void configure_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int16_t x = 120, y = 36;
    const uint16_t w = 140, h = 70;
    ex->len = fc_configure_window(ex->bytes, sizeof ex->bytes, 1, x, y, w, h);
    snprintf(ex->call, sizeof ex->call, "fc_configure_window(buf, max, 1, %d, %d, %u, %u);", x,
             y, w, h);
    api_field(ex, "configure", 1);
    id_field(ex);
    rect_fields(ex);
    const FcInsets in = { 14, 3, 3, 3 };
    fb_rect(fb, (int16_t)(ox + 20), (int16_t)(oy + 14), 110, 56, C_SKY);   // where it was
    api_label(fb, ox, oy, 24, 52, "before");
    mini_window(fb, ox, oy, x, y, w, h, in, TITLE_COLOR, C_CYAN);
    api_mark_point(fb, ox, oy, x, y, API_LABEL_ABOVE);
    api_dimension_h(fb, ox, oy, x, y + h + 6, w, "w", API_LABEL_ON);
}

const ApiFunc api_fc_configure_window = {
    "fc_configure_window", 0x92, "Configure window",
    "int fc_configure_window(uint8_t *buf, size_t max, uint16_t id, int16_t x, int16_t y, "
    "uint16_t w, uint16_t h);",
    { "Moves or resizes the window, keeping its place in the stack. A move",
      "copies its pixels: only what comes out from under others is exposed.",
      "A resize exposes it all (double-buffered: remakes the buffers). The",
      "windows it uncovers get Exposes too; no \"configured\" comes back." },
    { { "id", "the window (not the root)" },
      { "x, y", "new outer corner on screen" },
      { "w, h", "new outer size, frame included; not 0" } },
    configure_example, true, false, nullptr,
};

// ---- Focus, target, insets -----------------------------------------------------

static void focus_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_set_focus(ex->bytes, sizeof ex->bytes, 2);
    snprintf(ex->call, sizeof ex->call, "fc_set_focus(buf, max, 2);");
    api_field(ex, "focus", 1);
    id_field(ex);
    const FcInsets in = { 14, 3, 3, 3 };
    mini_window(fb, ox, oy, 24, 14, 150, 80, in, TITLE_COLOR, C_SKY);
    mini_window(fb, ox, oy, 104, 40, 150, 74, in, C_DARK_ORANGE, C_CYAN);
    api_label(fb, ox, oy, 28, 14, "1");
    api_label(fb, ox, oy, 108, 40, "2: keys, on top");
}

const ApiFunc api_fc_set_focus = {
    "fc_set_focus", 0x93, "Set focus",
    "int fc_set_focus(uint8_t *buf, size_t max, uint16_t id);",
    { "Keyboard events go to this window from now on, and it is raised to",
      "the top of its layer. \"Focus changed\" comes back when the focus",
      "moves. A mouse press does the same for the window under the pointer",
      "(a popup is only raised)." },
    { { "id", "the window; 0, the root, can have the focus too" } },
    focus_example, true, false, nullptr,
};

static void target_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = fc_set_target(ex->bytes, sizeof ex->bytes, 1, FC_PART_FRAME);
    snprintf(ex->call, sizeof ex->call,
             "fc_set_target(buf, max, 1, FC_PART_FRAME);  // then draw the title bar");
    api_field(ex, "target", 1);
    id_field(ex);
    api_field(ex, "part", 1);
    const FcInsets in = { 18, 4, 4, 4 };
    const int x = 40, y = 22;
    mini_window(fb, ox, oy, x, y, 200, 90, in, TITLE_COLOR, C_CYAN);
    gfx_text(fb, ox + x + 28, oy + y + 2, gfx_fortuna(), C_WHITE, "Title");
    api_mark_label(fb, ox, oy, x, y, "frame (0,0)", API_LABEL_ABOVE);
    api_mark_label(fb, ox, oy, x + in.left, y + in.top, "client (0,0)", API_LABEL_BELOW);
}

const ApiFunc api_fc_set_target = {
    "fc_set_target", 0x94, "Set target",
    "int fc_set_target(uint8_t *buf, size_t max, uint16_t window, FcPart part);",
    { "Drawing commands (0x20-0x2B, 0x2E) then draw into this part of the",
      "window, in its coordinates, clipped to it and to what shows of it;",
      "a double-buffered client area: into its back buffer, all of it.",
      "GUI mode starts on the root's client area, the whole screen." },
    { { "window", "the window, 0 = the root" },
      { "part", "FC_PART_CLIENT: from the client area's corner; FC_PART_FRAME: from "
                "the outer corner, never drawing on the client area" } },
    target_example, true, false, nullptr,
};

static void insets_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const FcInsets in = { .top = 20, .left = 4, .bottom = 4, .right = 4 };
    ex->len = fc_set_insets(ex->bytes, sizeof ex->bytes, 1, in);
    snprintf(ex->call, sizeof ex->call,
             "fc_set_insets(buf, max, 1, (FcInsets){ .top = %u, .left = %u, .bottom = %u, "
             ".right = %u });",
             in.top, in.left, in.bottom, in.right);
    api_field(ex, "insets", 1);
    id_field(ex);
    api_field(ex, "top", 2);
    api_field(ex, "left", 2);
    api_field(ex, "bottom", 2);
    api_field(ex, "right", 2);
    const int x = 60, y = 14;
    mini_window(fb, ox, oy, x, y, 170, 96, in, TITLE_COLOR, C_CYAN);
    api_dimension_v(fb, ox, oy, x + 120, y, in.top, "top");
    api_label(fb, ox, oy, x + 30, y + 50, "client area");
}

const ApiFunc api_fc_set_insets = {
    "fc_set_insets", 0x95, "Set insets",
    "int fc_set_insets(uint8_t *buf, size_t max, uint16_t window, FcInsets insets);",
    { "Changes the frame's widths: the whole window is filled with its",
      "background and exposed again, frame and client area. Insets larger",
      "than the window leave no client area. Not for the root or popups." },
    { { "window", "the window" }, { "insets", "top, left, bottom, right in pixels" } },
    insets_example, true, false, nullptr,
};

// ---- Zones ---------------------------------------------------------------------

// A zone's coordinate on a frame `size` pixels long: >= 0 (or > 0 for the
// far edge) from the left/top, otherwise from the right/bottom.
static int anchor(int v, int size, bool far)
{
    return far ? (v > 0 ? v : size + v) : (v >= 0 ? v : size + v);
}

static void zones_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    static const FcZone zones[] = {
        { 4, 4, -44, 24, FC_ZONE_MOVE },
        { -24, 4, -4, 24, FC_ZONE_BUTTON(0) },
        { -8, -8, 0, 0, FC_ZONE_RESIZE_BOTTOM_RIGHT },
    };
    ex->len = fc_define_zone_set(ex->bytes, sizeof ex->bytes, 0, zones, 3);
    snprintf(ex->call, sizeof ex->call,
             "fc_define_zone_set(buf, max, 0, zones, 3);  // the three below");
    api_field(ex, "zone set", 1);
    api_field(ex, "set", 1);
    api_field(ex, "count", 1);
    for (int i = 0; i < 3; i++) {
        api_field(ex, "x1", 2);
        api_field(ex, "y1", 2);
        api_field(ex, "x2", 2);
        api_field(ex, "y2", 2);
        api_field(ex, "action", 1);
    }
    const FcInsets in = { 28, 4, 4, 4 };
    const int x = 20, y = 8, w = 248, h = 106;
    mini_window(fb, ox, oy, x, y, w, h, in, C_BLACK, C_NAVY);
    static const uint8_t colors[] = { C_GREEN, C_RED, C_ORANGE };
    static const char *const labels[] = { "move", "button 0", "resize" };
    for (int i = 0; i < 3; i++) {
        int x1 = anchor(zones[i].x1, w, false), x2 = anchor(zones[i].x2, w, true);
        int y1 = anchor(zones[i].y1, h, false), y2 = anchor(zones[i].y2, h, true);
        fb_fill_rect(fb, (int16_t)(ox + x + x1), (int16_t)(oy + y + y1), (uint16_t)(x2 - x1),
                     (uint16_t)(y2 - y1), colors[i]);
    }
    api_label(fb, ox, oy, x + 8, y + 7, "(4,4)-(-44,24): move");
    api_label(fb, ox, oy, x + w - 70, y + 34, "(-24,4)-(-4,24)");
    api_label(fb, ox, oy, x + w - 70, y + 48, labels[1]);
    api_label(fb, ox, oy, x + 8, y + h - 34, "(-8,-8)-(0,0): resize");
}

const ApiFunc api_fc_define_zone_set = {
    "fc_define_zone_set", 0x97, "Define zone set",
    "int fc_define_zone_set(uint8_t *buf, size_t max, uint8_t set, const FcZone *zones, "
    "uint8_t count);",
    { "Rectangles on a frame and what a left press there does: the card moves",
      "the window, resizes it with a rubber band (\"resize requested\" at the",
      "release), or sends \"frame button\" events. First match wins. Negative",
      "coordinates count from the right/bottom, so zones follow the size." },
    { { "set", "0-7; every window using it follows at once" },
      { "zones", "x1, y1, x2, y2 (x2, y2 exclusive; <= 0: from the far edge), action" },
      { "action", "FC_ZONE_MOVE, FC_ZONE_RESIZE_* (edges, corners), FC_ZONE_BUTTON(n)" },
      { "count", "0-16; 0 empties the set" } },
    zones_example, true, false, nullptr,
};

static void window_zones_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_window_zone_set(ex->bytes, sizeof ex->bytes, 1, 2);
    snprintf(ex->call, sizeof ex->call, "fc_window_zone_set(buf, max, 1, 2);");
    api_field(ex, "zones", 1);
    id_field(ex);
    api_field(ex, "set", 1);
}

const ApiFunc api_fc_window_zone_set = {
    "fc_window_zone_set", 0x98, "Window zone set",
    "int fc_window_zone_set(uint8_t *buf, size_t max, uint16_t id, uint8_t set);",
    { "Which zone set the window's frame uses: say, one for dialogs that",
      "can't be resized. New normal windows use set 0. Not for the root or",
      "popups." },
    { { "id", "the window" }, { "set", "0-7, or FC_ZONE_SET_NONE: no zones" } },
    window_zones_example, false, false, nullptr,
};

static void background_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = fc_set_background(ex->bytes, sizeof ex->bytes, 0, C_BLUE);
    snprintf(ex->call, sizeof ex->call, "fc_set_background(buf, max, 0, %d);  // the desktop",
             C_BLUE);
    api_field(ex, "background", 1);
    id_field(ex);
    api_field(ex, "color", 1);
}

const ApiFunc api_fc_set_background = {
    "fc_set_background", 0x99, "Set background",
    "int fc_set_background(uint8_t *buf, size_t max, uint16_t id, uint8_t color);",
    { "The color the card fills the window's newly visible areas with from",
      "now on (nothing is filled at once). The root starts black: a desktop",
      "color there hides the moment before the window manager repaints." },
    { { "id", "the window, 0 = the root" },
      { "color", "palette index, or FC_BACKGROUND_NONE: left as it was" } },
    background_example, false, false, nullptr,
};

static void clip_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    const int cx = 10, cy = 22, cw = 120, ch = 18;   // the clip, client coordinates
    ex->len = fc_set_clip(ex->bytes, sizeof ex->bytes, cx, cy, cw, ch);
    snprintf(ex->call, sizeof ex->call,
             "fc_set_clip(buf, max, %d, %d, %d, %d);  // a label's box, then draw it", cx, cy,
             cw, ch);
    api_field(ex, "clip", 1);
    rect_fields(ex);
    const FcInsets in = { 18, 4, 4, 4 };
    const int x = 40, y = 14;
    mini_window(fb, ox, oy, x, y, 200, 90, in, TITLE_COLOR, C_CYAN);
    // The label as the card draws it under this clip: box and text cut at
    // its edges, the text starting left of the box and running past it.
    int bx = ox + x + in.left + cx, by = oy + y + in.top + cy;
    FbClip saved = fb->clip;
    fb_set_clip(fb, 0, 0, &(FbRect){ (int16_t)bx, (int16_t)by, (int16_t)(bx + cw),
                                     (int16_t)(by + ch) }, 1);
    fb_fill_rect(fb, (int16_t)(bx - 20), (int16_t)(by - 20), 200, 60, C_YELLOW);
    gfx_text(fb, bx - 4, by + 2, gfx_fortuna(), C_BLACK, "A label longer than its box");
    fb->clip = saved;
    api_mark_label(fb, ox, oy, x + in.left + cx, y + in.top + cy, "(10,22)", API_LABEL_ABOVE);
    api_dimension_h(fb, ox, oy, x + in.left + cx, y + in.top + cy + ch + 6, cw, "w",
                    API_LABEL_ON);
}

const ApiFunc api_fc_set_clip = {
    "fc_set_clip", 0x9A, "Set clip",
    "int fc_set_clip(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t w, uint16_t h);",
    { "Drawing then stays inside this rectangle of the target too, cut at",
      "the pixel (half a glyph): each widget inside its own box. Set target",
      "clears it, so it never leaks. Graphics mode: clips the screen." },
    { { "x, y", "corner, in the target part's coordinates" },
      { "w, h", "size; 0 draws nothing until the clip changes" } },
    clip_example, true, false, nullptr,
};
