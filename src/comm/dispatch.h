// Bytecode dispatcher: runs the complete commands waiting in the receive
// queue (protocol.md), using the table in commands.c. An unknown opcode's
// byte is skipped, and each run of skipped bytes is logged once. List
// commands (pixel lists, polylines) run item by item as their bytes arrive;
// stream commands (uploads, raw pixels) get their data in chunks.
#pragma once

#include "framebuffer/framebuffer.h"

#define PROTOCOL_VERSION 2

// Info query's maximum windows, root included: 0 = no GUI mode (yet: task 17.2).
#define GUI_MAX_WINDOWS 0

// Sets the framebuffer the drawing commands draw into and forgets any
// command half received.
void dispatch_reset(Framebuffer *fb);

// Runs every command that has fully arrived; a partial one waits for the
// rest of its bytes. While a buffer swap is pending (until the next VSync),
// commands wait in the queue.
void dispatch_run(void);

// Acts on a resync pulse (rxq_resync), if one came: drops the bytes received
// before it and abandons a list or stream command cut off by it (logged).
// dispatch_run does this itself between commands; comm_core_run calls it
// when the dispatcher doesn't run (demo).
void dispatch_resync(void);

// Trace: print every command run (opcode, name, parameter bytes) to stdout,
// so you can see what the host sends. No-ops and list items are not printed.
// Off by default.
void dispatch_set_trace(bool on);
