// Output (video) virtual module: shows the framebuffer. One implementation
// per platform, chosen at build time.
//
// The output runs on Core 1 (the main thread in the visual emulator; the
// only thread in the test and WebAssembly builds). At each VSync, the start
// of vertical blanking, it calls fb_vsync on the framebuffer it shows, which
// carries out a requested buffer swap, then fb_fps_vsync. The FPS overlay
// (framebuffer fps.h) and the mouse pointer (pointer.h) are drawn on top of
// the shown buffer.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Resolutions this output can show: bit r set = FbResolution r (the same
// bits as the info query's resolution capabilities). Fixed per platform;
// callable any time, even before output_start.
uint8_t output_resolutions(void);

// Starts showing fb at its current mode; fb must outlive the output. Call it
// on Core 1 (on the Pico 2 the video interrupt is installed on the calling
// core). Returns false (after logging why) if the output cannot start.
bool output_start(Framebuffer *fb);

// Core 0: switches the framebuffer to a new mode (fb_set_mode) on the
// output's side, between two frames, so the video never reads freed memory;
// blocks until done. Returns false, after logging why, when the mode is
// rejected; the framebuffer keeps its old mode (contents cleared).
bool output_set_mode(FbResolution resolution, bool double_buffer);

// VSyncs since output_start; any core may read it.
uint32_t output_vsync_count(void);

// A microsecond clock (wraps after ~71 minutes: compare differences); any
// core may read it. The test emulator has no clock: its time moves only with
// output_frame, 16667 us per call.
uint32_t output_time_us(void);

// One pass of Core 1's loop, which also polls the input: shows the current
// frame and waits for the next one (~60 Hz). Returns false when the user
// asked to quit. The test emulator has no clock: each call there is one
// VSync. On the Pico 2 the video runs by itself in interrupts: a call only
// sleeps until the next interrupt (about one per line) and carries out a
// pending mode switch.
bool output_frame(void);

// Stops the video and frees what output_start took; fb is left alone.
void output_stop(void);

// Audible bell: starts a short beep (~100 ms) and returns at once; a call
// during a beep starts it over. Any core may call it. (The visual bell is
// drawn by the terminal, not here.)
void output_bell(void);
