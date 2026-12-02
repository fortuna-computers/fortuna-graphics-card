#include "drag.h"

#include "gui/windows.h"
#include "gui_commands.h"
#include "output/output.h"

#include <stdio.h>

static struct {
    bool moving;
    uint16_t window;
    GuiRect start;           // the window at the press
    int grab_dx, grab_dy;    // the pointer from the window's corner at the press
    int x, y;                // the pointer now
    uint32_t vsync;          // output_vsync_count() at the last move (or the press)
} drag;

void drag_reset(void)
{
    drag.moving = false;
}

bool drag_moving(void)
{
    return gui_active() && drag.moving;
}

void drag_start(uint16_t window, int x, int y)
{
    if (!gui_window_rect(window, &drag.start)) {
        fprintf(stderr, "comm: drag of window %u: no such window\n", window);
        return;
    }
    drag.moving = true;
    drag.window = window;
    drag.grab_dx = x - drag.start.x;
    drag.grab_dy = y - drag.start.y;
    drag.x = x;
    drag.y = y;
    drag.vsync = output_vsync_count();
    printf("comm: window %u: drag started at %d,%d\n", window, drag.start.x, drag.start.y);
}

void drag_pointer(int x, int y)
{
    drag.x = x;
    drag.y = y;
}

static int16_t to_i16(int v)
{
    return (int16_t)(v > INT16_MAX ? INT16_MAX : v < INT16_MIN ? INT16_MIN : v);
}

// The window as it is now; false (and the drag ends) when it went away
// meanwhile.
static bool window_now(GuiRect *now)
{
    if (gui_window_rect(drag.window, now))
        return true;
    fprintf(stderr, "comm: window %u went away during a drag\n", drag.window);
    drag.moving = false;
    return false;
}

// Where the pointer takes the window (keeping its size now: the WM may
// have resized it meanwhile).
static GuiRect wanted(GuiRect now)
{
    return (GuiRect){ to_i16(drag.x - drag.grab_dx), to_i16(drag.y - drag.grab_dy), now.w,
                      now.h };
}

static bool same_place(GuiRect a, GuiRect b)
{
    return a.x == b.x && a.y == b.y;
}

void drag_step(void)
{
    if (!drag_moving())
        return;
    uint32_t vsync = output_vsync_count();
    GuiRect now;
    if (vsync == drag.vsync || !window_now(&now))
        return;
    GuiRect to = wanted(now);
    if (same_place(to, now))
        return;
    gui_configure(drag.window, to);
    drag.vsync = vsync;
}

void drag_release(int x, int y)
{
    bool moving = drag_moving();
    drag.moving = false;
    GuiRect now;
    if (!moving || !gui_window_rect(drag.window, &now))
        return;
    drag.x = x;
    drag.y = y;
    GuiRect to = wanted(now);
    if (same_place(to, drag.start)) {
        printf("comm: window %u: drag ended where it started\n", drag.window);
    } else {
        printf("comm: window %u: dragged to %d,%d\n", drag.window, to.x, to.y);
        gui_commands_send_configured(drag.window, to);   // before the last move's Exposes
    }
    if (!same_place(to, now))
        gui_configure(drag.window, to);
}

void drag_cancel(void)
{
    if (!drag_moving())
        return;
    GuiRect now;
    if (!window_now(&now))
        return;
    drag.moving = false;
    printf("comm: window %u: drag cancelled, back to %d,%d\n", drag.window, drag.start.x,
           drag.start.y);
    GuiRect back = { drag.start.x, drag.start.y, now.w, now.h };
    if (!same_place(back, now))
        gui_configure(drag.window, back);
}
