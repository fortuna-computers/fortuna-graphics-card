// Output (video) virtual module: shows the framebuffer. One implementation
// per platform, chosen at build time.
//
// The output runs on Core 1 (the main thread in the visual emulator; the
// only thread in the test and WebAssembly builds). At each VSync, the start
// of vertical blanking, it calls fb_vsync on the framebuffer it shows, which
// carries out a requested buffer swap.
//
// Still provisional (task 3.1): supported resolutions and the bell; see
// doc/OPEN_QUESTIONS.md.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Starts showing fb at its current mode; fb must outlive the output. Returns
// false (after logging why) if the output cannot start.
bool output_start(Framebuffer *fb);

// Core 0: switches the framebuffer to a new mode (fb_set_mode) on the
// output's side, between two frames, so the video never reads freed memory;
// blocks until done. Returns false, after logging why, when the mode is
// rejected; the framebuffer keeps its old mode (contents cleared).
bool output_set_mode(FbResolution resolution, bool double_buffer);

// VSyncs since output_start; any core may read it.
uint32_t output_vsync_count(void);

// The output's frame loop, on Core 1: shows the current frame and waits for
// the next one (~60 Hz). Returns false when the user asked to quit. The test
// emulator has no clock: each call there is one VSync.
bool output_frame(void);

void output_stop(void);
