// Swaps and "frame shown" events (protocol.md § Window double buffer,
// § Frame events): 0x2C in graphics mode and 0x9C swap window in GUI mode
// wait for the next VSync; once it has passed, the window's buffers flip
// and the host gets a "frame shown" event if it asked for them.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Forgets a swap waiting and turns graphics mode's frame events off (card
// start).
void frames_reset(void);

// A swap of window (0 in graphics mode: the screen) asked for: the
// commands after it wait for the next VSync (fb_request_swap), then
// frames_vsync_passed carries it out. window_swap: 0x9C (GUI mode), whose
// buffers flip on Core 0 after the VSync.
void frames_swap(Framebuffer *fb, bool window_swap, uint16_t window);

// The dispatcher, whenever no swap is pending: finishes the swap waited
// for, if any (the window's copy, the "frame shown" event).
void frames_vsync_passed(void);

// Graphics mode's frame events (window 0), kept across mode switches like
// motion events.
void frames_set_graphics_events(bool on);
