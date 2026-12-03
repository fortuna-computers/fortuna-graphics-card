#include "resize.h"

#include "bytes.h"
#include "events.h"
#include "framebuffer/band.h"
#include "gui/windows.h"
#include "gui/zones.h"

#include <stdio.h>

// Which edges each resize zone drags, by action.
typedef struct {
    bool top, bottom, left, right;
    const char *name;
} Edges;

static const Edges edges_of[] = {
    [GUI_ZONE_RESIZE_TOP] = { .top = true, .name = "top" },
    [GUI_ZONE_RESIZE_TOP + 1] = { .bottom = true, .name = "bottom" },
    [GUI_ZONE_RESIZE_TOP + 2] = { .left = true, .name = "left" },
    [GUI_ZONE_RESIZE_TOP + 3] = { .right = true, .name = "right" },
    [GUI_ZONE_RESIZE_TOP + 4] = { .top = true, .left = true, .name = "top-left" },
    [GUI_ZONE_RESIZE_TOP + 5] = { .top = true, .right = true, .name = "top-right" },
    [GUI_ZONE_RESIZE_TOP + 6] = { .bottom = true, .left = true, .name = "bottom-left" },
    [GUI_ZONE_RESIZE_BOTTOM_RIGHT] = { .bottom = true, .right = true, .name = "bottom-right" },
};

static Framebuffer *band_fb;

static struct {
    bool on;
    uint16_t window;
    Edges edges;
    GuiRect start;           // the window at the press
    int press_x, press_y;    // the pointer at the press
    int x, y;                // the pointer now
    FbRect shown;            // the band as last shown
} resize;

void resize_init(Framebuffer *fb)
{
    band_fb = fb;
}

static void end(void)
{
    resize.on = false;
    if (band_fb != nullptr)
        fb_band_hide(band_fb);
}

void resize_reset(void)
{
    end();
}

bool resize_active(void)
{
    return gui_active() && resize.on;
}

void resize_start(uint16_t window, uint8_t action, int x, int y)
{
    if (action < GUI_ZONE_RESIZE_TOP || action > GUI_ZONE_RESIZE_BOTTOM_RIGHT) {
        fprintf(stderr, "comm: resize of window %u: action %u is no resize\n", window, action);
        return;
    }
    if (!gui_window_rect(window, &resize.start)) {
        fprintf(stderr, "comm: resize of window %u: no such window\n", window);
        return;
    }
    resize.on = true;
    resize.window = window;
    resize.edges = edges_of[action];
    resize.press_x = resize.x = x;
    resize.press_y = resize.y = y;
    resize.shown = (FbRect){};
    printf("comm: window %u: resize by the %s started at %d,%d %ux%u\n", window,
           resize.edges.name, resize.start.x, resize.start.y, resize.start.w, resize.start.h);
    resize_step();
}

void resize_pointer(int x, int y)
{
    resize.x = x;
    resize.y = y;
}

static int16_t to_i16(int v)
{
    return (int16_t)(v > INT16_MAX ? INT16_MAX : v < INT16_MIN ? INT16_MIN : v);
}

// One axis of the band: the edges [low, high) of the window now, the
// dragged ones moved by delta from where they were at the press, the
// size kept at least `least`.
static void axis(int *low, int *high, bool drag_low, bool drag_high, int start_low,
                 int start_high, int delta, int least)
{
    if (drag_low) {
        *low = start_low + delta;
        if (*low > *high - least)
            *low = *high - least;
    }
    if (drag_high) {
        *high = start_high + delta;
        if (*high < *low + least)
            *high = *low + least;
    }
}

// The band for the window as it is now; false (and the resize ends) when
// it went away.
static bool band_now(FbRect *band)
{
    GuiRect now;
    GuiInsets in;
    if (!gui_window_rect(resize.window, &now) || !gui_window_insets(resize.window, &in)) {
        fprintf(stderr, "comm: window %u went away during a resize\n", resize.window);
        end();
        return false;
    }
    int left = now.x, right = now.x + now.w, top = now.y, bottom = now.y + now.h;
    const GuiRect *s = &resize.start;
    const Edges *e = &resize.edges;
    axis(&left, &right, e->left, e->right, s->x, s->x + s->w, resize.x - resize.press_x,
         in.left + in.right + 1);
    axis(&top, &bottom, e->top, e->bottom, s->y, s->y + s->h, resize.y - resize.press_y,
         in.top + in.bottom + 1);
    *band = (FbRect){ to_i16(left), to_i16(top), to_i16(right), to_i16(bottom) };
    return true;
}

static bool same_rect(FbRect a, FbRect b)
{
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

void resize_step(void)
{
    if (!resize.on)
        return;
    if (!gui_active()) {
        printf("comm: window %u: resize ended by leaving GUI mode\n", resize.window);
        end();
        return;
    }
    FbRect band;
    if (!band_now(&band) || same_rect(band, resize.shown))
        return;
    resize.shown = band;
    fb_band_show(band_fb, band);
}

// Resize requested (type 7): window, x, y, width, height.
static void send_resize_requested(uint16_t window, FbRect r)
{
    uint8_t e[EVENT_RESIZE_REQUESTED_SIZE] = { EVENT_RESIZE_REQUESTED, event_flags(false, 0) };
    put_u16(&e[2], window);
    put_u16(&e[4], (uint16_t)r.left);
    put_u16(&e[6], (uint16_t)r.top);
    put_u16(&e[8], (uint16_t)(r.right - r.left));
    put_u16(&e[10], (uint16_t)(r.bottom - r.top));
    event_push(e, sizeof e);
}

void resize_release(int x, int y)
{
    if (!resize_active()) {
        end();
        return;
    }
    resize_pointer(x, y);
    FbRect band;
    GuiRect now;
    if (!band_now(&band) || !gui_window_rect(resize.window, &now))
        return;
    end();
    if (band.left == now.x && band.top == now.y && band.right - band.left == now.w
        && band.bottom - band.top == now.h) {
        printf("comm: window %u: resize ended on the window's own size\n", resize.window);
        return;
    }
    printf("comm: window %u: resize requested %d,%d %dx%d\n", resize.window, band.left,
           band.top, band.right - band.left, band.bottom - band.top);
    send_resize_requested(resize.window, band);
}

void resize_cancel(void)
{
    if (!resize_active())
        return;
    printf("comm: window %u: resize cancelled\n", resize.window);
    end();
}
