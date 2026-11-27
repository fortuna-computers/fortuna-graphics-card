// Output (video) virtual module: shows the framebuffer. One implementation
// per platform, chosen at build time.
//
// PROVISIONAL walking-skeleton interface (task 10.1). The real interface
// (resolutions, VSync notification, bell) is designed in task 3.1; see
// doc/OPEN_QUESTIONS.md.
#pragma once

#include "framebuffer/framebuffer.h"

// Starts showing fb, which must outlive the output. Returns false (after
// logging why) if the output cannot start.
bool output_start(const Framebuffer *fb);

// Shows the current framebuffer contents and waits for the next frame
// (~60 Hz). Returns false when the user asked to quit.
bool output_frame(void);

void output_stop(void);
