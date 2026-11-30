// Corner dots: a dark green pixel on each corner of the screen where it would
// otherwise be black, so a VGA monitor's AUTO adjustment can find the edges
// of the picture even on a mostly black screen. Always on, in every mode.
// Like the pointer and the FPS overlay, the output draws them on a copy of
// rows 0 and height-1; they never touch the pixels (screenshots don't show
// them; the test emulator's capture does).
#pragma once

#include "framebuffer.h"

enum { FB_CORNER_DOT_COLOR = 0x2 };   // dark green

static inline bool fb_corner_dots_on_row(const Framebuffer *fb, int row)
{
    return row == 0 || row == fb->height - 1;
}

// Turns the black corner pixels of framebuffer row `row` in row_copy (a copy
// of that row, fb->stride bytes, other overlays already drawn) dark green.
// Does nothing on other rows. In RAM on the Pico (video interrupt).
void fb_corner_dots_overlay_row(const Framebuffer *fb, int row, uint8_t *row_copy);
