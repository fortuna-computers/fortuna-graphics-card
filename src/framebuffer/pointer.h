// Mouse pointer: a fixed 12x12 arrow the output draws on top of the screen
// (framebuffer.md). The framebuffer owns its state and image, but never
// writes it into the pixels: each output copies a screen row, lays the
// pointer over the copy with fb_pointer_overlay_row and shows the copy.
//
// Threads: the input module moves the pointer and the output reads it, both
// on Core 1; Core 0 only shows or hides it (command 0xF2).
#pragma once

#include "framebuffer.h"

enum { FB_POINTER_WIDTH = 12, FB_POINTER_HEIGHT = 12 };

// The pointer as one frame shows it. An output takes it once per frame
// (fb_pointer_frame) so a move in the middle of a frame can't tear it.
typedef struct {
    int16_t x;
    int16_t y;
    bool visible;
} FbPointerFrame;

static inline FbPointerFrame fb_pointer_frame(const Framebuffer *fb)
{
    return (FbPointerFrame){
        .x = fb->pointer.x,
        .y = fb->pointer.y,
        .visible = atomic_load_explicit(&fb->pointer.visible, memory_order_relaxed),
    };
}

static inline bool fb_pointer_on_row(FbPointerFrame p, int row)
{
    return p.visible && row >= p.y && row < p.y + FB_POINTER_HEIGHT;
}

// Core 0 (command 0xF2).
static inline void fb_pointer_show(Framebuffer *fb, bool visible)
{
    atomic_store_explicit(&fb->pointer.visible, visible, memory_order_relaxed);
}

// Core 1 (input): moves the tip by (dx, dy) pixels, kept inside the
// framebuffer; the rest of the arrow may hang off the right and bottom edges.
void fb_pointer_move(Framebuffer *fb, int dx, int dy);

// Draws the pointer's pixels of framebuffer row `row` into row_copy, a copy
// of that row (fb->stride bytes, same format). Does nothing when the pointer
// is hidden or doesn't cross the row. On the Pico it runs in the video
// interrupt, so it lives in RAM there.
void fb_pointer_overlay_row(const Framebuffer *fb, FbPointerFrame p, int row, uint8_t *row_copy);
