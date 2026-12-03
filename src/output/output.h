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
#include "output/edid.h"

#include <stdint.h>

// Shape of the monitor; same numbers as command 0x02. On 4:3 the signal is
// 640x480@60; on 16:9 it is 848x480@60, where the 4:3 resolutions show
// pillarboxed (104 black pixels on each side).
typedef enum {
    OUTPUT_ASPECT_4_3 = 0,
    OUTPUT_ASPECT_16_9 = 1,
} OutputAspect;

// The monitor shape; 4:3 until set. Any core, any time.
OutputAspect output_aspect(void);

// Core 0 (or before output_start): sets the monitor shape. The signal
// changes between two frames (blocks until done); the framebuffer is left
// alone. Returns false, after logging why, when 4:3 is asked while a 16:9
// resolution is shown.
bool output_set_aspect(OutputAspect aspect);

// Resolutions this output can show at the current aspect: bit r set =
// FbResolution r (the same bits as the info query's resolution
// capabilities): 0-2 on 4:3, 0-5 on 16:9. Callable any time, even before
// output_start.
uint8_t output_resolutions(void);

// The monitor's EDID block 0 (edid.h decodes it), read once at power-on (on
// the Pico 2 by output_start, over DDC; the emulators make one up). False
// when the monitor didn't answer or sent a bad block (logged then): no
// cable, an old monitor, or a switch or adapter in between. Core 0, after
// output_start.
bool output_edid(uint8_t edid[EDID_SIZE]);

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

// The framebuffer row the video is sending now (0 to height - 1; in
// 240-line modes each row is sent twice), OUTPUT_SCAN_BLANKING in vertical
// blanking, or OUTPUT_NO_BEAM on outputs that read the whole frame at once
// (the emulators: as a row below every other, so nothing waits for it).
// Core 0 uses it to draw a part of the screen while the video isn't there
// (a window dragged by the card: comm drag.c). Any core may call it.
enum { OUTPUT_SCAN_BLANKING = -1, OUTPUT_NO_BEAM = 0x7FFF };
int output_scan_row(void);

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
