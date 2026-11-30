// Box overlay: a small picture shown in the middle of the screen (the RAM
// map, src/memmap/). Like the FPS box and the pointer, the output draws it on
// a copy of each row it covers; it never touches the pixels, so whatever
// draws into the framebuffer (host commands, the terminal, the demo, an
// application on the card) goes on underneath, and screenshots don't show it.
//
// The picture is kept run-length encoded (PackBits), row by row: a control
// byte c, then c + 1 literal bytes (c < 128) or one byte repeated c - 126
// times (2..129). Mostly plain pictures take a fraction of their size.
//
// Core 1 only (the input shows and hides it, the output draws it), so the
// video interrupt never sees it half built. It survives mode switches and
// stays centred.
#pragma once

#include "framebuffer.h"

// Paints the picture into strip, a framebuffer as wide as the picture and a
// few rows high: what belongs at picture row `top` goes to strip row 0, so
// the painter draws as usual with every y shifted up by `top` (drawing is
// clipped to the strip). Called a few times per strip.
typedef void (*FbBoxPainter)(Framebuffer *strip, int top, void *context);

// Builds the picture (width x height, width a multiple of 8 pixels) and
// shows it, replacing any shown one. Returns false, after logging, on a bad
// size or when there is no memory for it (nothing shown then).
bool fb_box_show(Framebuffer *fb, int width, int height, FbBoxPainter paint, void *context);

// Hides the picture and frees it (nothing happens when none is shown).
void fb_box_hide(Framebuffer *fb);

static inline bool fb_box_shown(const Framebuffer *fb)
{
    return atomic_load_explicit(&fb->box.on, memory_order_acquire);
}

// The picture's top-left corner on fb's screen: centred, x on a multiple of
// 8 pixels so its rows start on a byte.
static inline int fb_box_x(const Framebuffer *fb)
{
    return (fb->width - fb->box.width) / 2 / 8 * 8;
}

static inline int fb_box_y(const Framebuffer *fb)
{
    return (fb->height - fb->box.height) / 2;
}

static inline bool fb_box_on_row(const Framebuffer *fb, int row)
{
    return fb_box_shown(fb) && fb->width >= fb->box.width && fb->height >= fb->box.height
           && row >= fb_box_y(fb) && row < fb_box_y(fb) + fb->box.height;
}

// Draws the picture's pixels of framebuffer row `row` into row_copy, a copy
// of that row (fb->stride bytes). Does nothing on rows it doesn't cover. In
// RAM on the Pico (video interrupt).
void fb_box_overlay_row(const Framebuffer *fb, int row, uint8_t *row_copy);
