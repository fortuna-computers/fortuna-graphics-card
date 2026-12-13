#include "frames.h"

#include "bytes.h"
#include "events.h"
#include "gui/windows.h"
#include "output/output.h"

static struct {
    bool waiting;        // a swap asked for, VSync not yet handled here
    bool window_swap;    // 0x9C: flip the window's buffers
    uint16_t window;
} swap;

static bool graphics_events;   // window 0 outside GUI mode

void frames_reset(void)
{
    swap.waiting = false;
    graphics_events = false;
}

void frames_set_graphics_events(bool on)
{
    graphics_events = on;
}

void frames_swap(Framebuffer *fb, bool window_swap, uint16_t window)
{
    swap.waiting = true;
    swap.window_swap = window_swap;
    swap.window = window;
    fb_request_swap(fb);
}

static_assert(EVENT_FRAME_SHOWN_SIZE == 6, "frame shown: type, flags, window, VSync count");

void frames_vsync_passed(void)
{
    if (!swap.waiting)
        return;
    swap.waiting = false;
    // The outputs count the VSync before they carry out the swap, so this
    // is the VSync the frame went on screen at.
    uint16_t vsync = (uint16_t)output_vsync_count();
    bool wanted = graphics_events;
    if (swap.window_swap) {
        gui_swap_window(swap.window);
        wanted = gui_wants_frame_events(swap.window);
    }
    if (!wanted)
        return;
    uint8_t e[EVENT_FRAME_SHOWN_SIZE] = { EVENT_FRAME_SHOWN, event_flags(false, 0) };
    put_u16(&e[2], swap.window);
    put_u16(&e[4], vsync);
    event_push(e, sizeof e);
}
