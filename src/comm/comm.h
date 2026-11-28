// Communication virtual module: brings host bytes in and sends events out.
// One transport per platform, chosen at build time; each only moves bytes
// through comm_core.h, so all protocol logic is shared.
#pragma once

#include "framebuffer/framebuffer.h"

// Starts the transport with empty queues; drawing commands draw into fb.
// Returns false, after logging why, if it cannot start.
bool comm_init(Framebuffer *fb);

// Core 0 work, called in a loop: moves bytes if the transport polls, then
// runs the commands that have arrived.
void comm_poll(void);

void comm_stop(void);
