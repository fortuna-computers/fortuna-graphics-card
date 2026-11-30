// Corner dots: a dark green pixel on each corner of the screen where it would
// otherwise be black, so a VGA monitor's AUTO adjustment can find the edges
// of the picture even on a mostly black screen. Always on, in every mode.
// Like the pointer and the FPS overlay, the output draws them on a copy of
// the row; they never touch the pixels (screenshots don't show them; the
// test emulator's capture does).
//
// When the dots aren't enough (a monitor that doesn't pick them up), the
// edge frame turns every pixel on the four edges of the screen white. The
// setup menu shows it while its "Monitor AUTO" item is picked.
#pragma once

#include "framebuffer.h"

enum {
    FB_CORNER_DOT_COLOR = 0x2,    // dark green
    FB_EDGE_FRAME_COLOR = 0xF,    // white
};

// Core 0 (the terminal's setup menu). Off at start; kept across mode switches.
static inline void fb_edge_frame_show(Framebuffer *fb, bool on)
{
    atomic_store_explicit(&fb->edge_frame, on, memory_order_relaxed);
}

static inline bool fb_edge_frame_shown(const Framebuffer *fb)
{
    return atomic_load_explicit(&fb->edge_frame, memory_order_relaxed);
}

static inline bool fb_corner_dots_on_row(const Framebuffer *fb, int row)
{
    return row == 0 || row == fb->height - 1 || fb_edge_frame_shown(fb);
}

// Turns the black corner pixels of framebuffer row `row` in row_copy (a copy
// of that row, fb->stride bytes, other overlays already drawn) dark green,
// or draws the edge frame's pixels of that row when it is shown. Does
// nothing on other rows. In RAM on the Pico (video interrupt).
void fb_corner_dots_overlay_row(const Framebuffer *fb, int row, uint8_t *row_copy);
