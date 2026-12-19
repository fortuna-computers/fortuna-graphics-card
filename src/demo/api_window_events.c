// API reference, window events: what the card sends in GUI mode about the
// windows themselves. As on the other event pages, the example's bytes are
// built with the card's own event types (comm/events.h) and fed to
// fc_parser_feed; the picture shows what the parser made of them.
#include "api_doc.h"
#include "api_funcs.h"
#include "comm/events.h"
#include "fortuna_client.h"
#include "gfx.h"

#include <stdio.h>

static void window_fields(ApiExample *ex, const char *type)
{
    api_field(ex, type, 1);
    api_field(ex, "flags", 1);
    api_field(ex, "window", 2);
}

static void rect_fields(ApiExample *ex)
{
    api_field(ex, "x", 2);
    api_field(ex, "y", 2);
    api_field(ex, "w", 2);
    api_field(ex, "h", 2);
}

// ---- Expose --------------------------------------------------------------------

static void expose_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = 0;
    api_put_event_start(ex, EVENT_EXPOSE, false, 0);
    api_put16(ex, 1);
    api_put8(ex, FC_PART_CLIENT);
    api_put16(ex, 0);
    api_put16(ex, 20);
    api_put16(ex, 120);
    api_put16(ex, 40);
    api_put8(ex, 0);
    snprintf(ex->call, sizeof ex->call, "window 1's client area, a band 120 x 40 at (0, 20)");
    window_fields(ex, "expose");
    api_field(ex, "part", 1);
    rect_fields(ex);
    api_field(ex, "count", 1);
    static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
    if (!api_parse_event(ex, &ev))
        return;
    char l[3][64];
    snprintf(l[0], sizeof l[0], "type = FC_EV_EXPOSE (%d), window %d", ev.type, ev.window);
    snprintf(l[1], sizeof l[1], "part %d, x %d, y %d, w %u, h %u", ev.part, ev.expose.x,
             ev.expose.y, ev.expose.w, ev.expose.h);
    snprintf(l[2], sizeof l[2], "count %u: the last one, repaint now", ev.expose.count);
    const char *lines[] = { "fc_parser_feed gives:", l[0], l[1], l[2] };
    api_show_lines(fb, ox, oy, lines, 4);
}

const ApiFunc api_ev_expose = {
    "Expose", 0, "event type 5",
    "typedef struct { int16_t x, y; uint16_t w, h; uint8_t count; } FcExpose;   // ev.expose",
    { "A part of a window to repaint: the card has filled it with the",
      "window's background. One window's Exposes come in a row, count saying",
      "how many are still to come, so a host can wait for 0 and repaint once.",
      "Never dropped from the event queue." },
    { { "part", "ev.part: client area or frame; x, y in its coordinates" },
      { "x, y, w, h", "the area" }, { "count", "Exposes still to come for this window" } },
    expose_example, true, true, nullptr,
};

// ---- Configured ----------------------------------------------------------------

static void configured_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = 0;
    api_put_event_start(ex, EVENT_CONFIGURED, false, 0);
    api_put16(ex, 3);
    api_put16(ex, 48);
    api_put16(ex, 48);
    api_put16(ex, 320);
    api_put16(ex, 240);
    snprintf(ex->call, sizeof ex->call, "window 3, placed by the card at its default size");
    window_fields(ex, "configured");
    rect_fields(ex);
    static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
    if (!api_parse_event(ex, &ev))
        return;
    char l[2][64];
    snprintf(l[0], sizeof l[0], "type = FC_EV_CONFIGURED (%d), window %d", ev.type, ev.window);
    snprintf(l[1], sizeof l[1], "x %d, y %d, w %u, h %u", ev.configured.x, ev.configured.y,
             ev.configured.w, ev.configured.h);
    const char *lines[] = { "fc_parser_feed gives:", l[0], l[1] };
    api_show_lines(fb, ox, oy, lines, 3);
}

const ApiFunc api_ev_configured = {
    "Configured", 0, "event type 6",
    "typedef struct { int16_t x, y; uint16_t w, h; } FcConfigured;   // ev.configured",
    { "The geometry the card chose for a window: after a create with",
      "FC_PLACE_AUTO or a size of 0 x 0 (before its Exposes), and at the",
      "end of a move by dragging. Not sent for the host's own configure." },
    { { "x, y", "outer corner on screen" }, { "w, h", "outer size, frame included" } },
    configured_example, true, true, nullptr,
};

// ---- Resize requested ----------------------------------------------------------

static void resize_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = 0;
    api_put_event_start(ex, EVENT_RESIZE_REQUESTED, false, 0);
    api_put16(ex, 1);
    api_put16(ex, 100);
    api_put16(ex, 80);
    api_put16(ex, 260);
    api_put16(ex, 150);
    snprintf(ex->call, sizeof ex->call, "the rubber band let go at 260 x 150");
    window_fields(ex, "resize req.");
    rect_fields(ex);
    static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
    if (!api_parse_event(ex, &ev))
        return;
    char l[3][64];
    snprintf(l[0], sizeof l[0], "type = FC_EV_RESIZE_REQUESTED (%d)", ev.type);
    snprintf(l[1], sizeof l[1], "window %d: x %d, y %d, w %u, h %u", ev.window,
             ev.resize_requested.x, ev.resize_requested.y, ev.resize_requested.w,
             ev.resize_requested.h);
    const char *lines[] = { "fc_parser_feed gives:", l[0], l[1],
                            "agree: fc_configure_window" };
    api_show_lines(fb, ox, oy, lines, 4);
}

const ApiFunc api_ev_resize_requested = {
    "Resize requested", 0, "event type 7",
    "typedef struct { int16_t x, y; uint16_t w, h; } FcResizeRequested;",
    { "A resize zone's drag ended: the rubber band's rectangle at the",
      "release. The window hasn't changed; the host sends configure if it",
      "agrees (or a size it prefers), or nothing. Esc during the drag, or",
      "a band left as the window was, sends nothing." },
    { { "x, y", "outer corner (dragging a left or top edge moves it)" },
      { "w, h", "outer size, at least the insets plus one client pixel" } },
    resize_example, true, true, nullptr,
};

// ---- Frame button --------------------------------------------------------------

static void frame_button_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = 0;
    api_put_event_start(ex, EVENT_FRAME_BUTTON, false, 0);
    api_put16(ex, 1);
    api_put8(ex, 0);
    api_put8(ex, 1);
    snprintf(ex->call, sizeof ex->call, "button 0 (close) released inside its zone");
    window_fields(ex, "frame button");
    api_field(ex, "button", 1);
    api_field(ex, "inside", 1);
    static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
    if (!api_parse_event(ex, &ev))
        return;
    char l[3][64];
    snprintf(l[0], sizeof l[0], "type = FC_EV_FRAME_BUTTON (%d)", ev.type);
    snprintf(l[1], sizeof l[1], "window %d, pressed = %s", ev.window,
             ev.pressed ? "true" : "false");
    snprintf(l[2], sizeof l[2], "button %u, inside = %s", ev.frame_button.button,
             ev.frame_button.inside ? "true" : "false");
    const char *lines[] = { "fc_parser_feed gives:", l[0], l[1], l[2], "so: close window 1" };
    api_show_lines(fb, ox, oy, lines, 5);
}

const ApiFunc api_ev_frame_button = {
    "Frame button", 0, "event type 8",
    "typedef struct { uint8_t button; bool inside; } FcFrameButton;   // ev.frame_button",
    { "A left press on a FC_ZONE_BUTTON(n) zone, and its release (ev.pressed).",
      "Draw the pressed look at the press; act only on a release with",
      "inside set, so sliding off cancels. No mouse-button events come for",
      "that press and release." },
    { { "button", "n of FC_ZONE_BUTTON(n), 0-127" },
      { "inside", "release: the pointer still in the zone (true at the press)" } },
    frame_button_example, true, true, nullptr,
};

// ---- Focus changed -------------------------------------------------------------

static void focus_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = 0;
    api_put_event_start(ex, EVENT_FOCUS_CHANGED, false, 0);
    api_put16(ex, 2);
    api_put16(ex, 1);
    snprintf(ex->call, sizeof ex->call, "a click on window 2 while window 1 had the focus");
    window_fields(ex, "focus");
    api_field(ex, "previous", 2);
    static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
    if (!api_parse_event(ex, &ev))
        return;
    char l[2][64];
    snprintf(l[0], sizeof l[0], "type = FC_EV_FOCUS_CHANGED (%d)", ev.type);
    snprintf(l[1], sizeof l[1], "window %d, previous %u", ev.window,
             ev.focus_changed.previous);
    const char *lines[] = { "fc_parser_feed gives:", l[0], l[1],
                            "redraw both title bars" };
    api_show_lines(fb, ox, oy, lines, 4);
}

const ApiFunc api_ev_focus_changed = {
    "Focus changed", 0, "event type 9",
    "typedef struct { uint16_t previous; } FcFocusChanged;   // ev.focus_changed",
    { "The keyboard focus moved to ev.window: a mouse press, fc_set_focus,",
      "or the focused window destroyed. It comes before the Exposes the",
      "raise causes, so the title bars can be drawn right the first time." },
    { { "window", "ev.window: the new focus" }, { "previous", "the window that had it" } },
    focus_example, true, true, nullptr,
};
