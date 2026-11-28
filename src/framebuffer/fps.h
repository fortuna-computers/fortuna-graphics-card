// FPS overlay (task 6.7, command 0x2D): how many swaps (0x2C) the host got
// done in the last second, shown as "NNN FPS" in the top-right corner in the
// built-in 7x14 font, white on a black box. Like the pointer, the output
// draws it on a copy of each row it covers; it never touches the pixels, so
// screenshots don't show it. Off at start; it survives mode switches.
//
// With a single buffer a 0x2C only waits for the VSync, but it still marks
// a finished frame, so it counts too; a host that never sends 0x2C shows 0.
#pragma once

#include "framebuffer.h"

enum {
    FB_FPS_CHARS = 7,                         // "NNN FPS"
    FB_FPS_MARGIN = 2,                        // black border around the text
    FB_FPS_WIDTH = FB_FPS_CHARS * 7 + 2 * FB_FPS_MARGIN,
    FB_FPS_HEIGHT = FB_FPS_TEXT_HEIGHT + 2 * FB_FPS_MARGIN,
    FB_FPS_PERIOD = 60,                       // VSyncs per update (~1 s)
};

// Core 0 (command 0x2D). Turning it on shows the last value at once (until
// the next update) rather than an empty box.
void fb_fps_show(Framebuffer *fb, bool on);

static inline bool fb_fps_on_row(const Framebuffer *fb, int row)
{
    return atomic_load_explicit(&fb->fps.on, memory_order_relaxed) && row >= 0
        && row < FB_FPS_HEIGHT;
}

// The output, at every VSync (after fb_vsync, if it calls it): every
// FB_FPS_PERIOD calls, the swaps counted become the shown value.
void fb_fps_vsync(Framebuffer *fb);

// Draws the overlay's pixels of framebuffer row `row` into row_copy, a copy
// of that row (fb->stride bytes). Does nothing when the overlay is off or
// doesn't cover the row. In RAM on the Pico (video interrupt).
void fb_fps_overlay_row(const Framebuffer *fb, int row, uint8_t *row_copy);
