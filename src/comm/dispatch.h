// Bytecode dispatcher: runs the complete commands waiting in the receive
// queue (protocol.md), using the table in commands.c. An unknown opcode's
// byte is skipped, and each run of skipped bytes is logged once. List
// commands (pixel lists, polylines) run item by item as their bytes arrive;
// stream commands (uploads, raw pixels) get their data in chunks.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stddef.h>
#include <stdint.h>

#define PROTOCOL_VERSION 7

// Sets the framebuffer the drawing commands draw into and forgets any
// command half received.
void dispatch_reset(Framebuffer *fb);

// Runs every command that has fully arrived; a partial one waits for the
// rest of its bytes. While a buffer swap is pending (until the next VSync),
// commands wait in the queue.
void dispatch_run(void);

// Runs the commands in bytes at once, as dispatch_run does for the SPI
// queue (comm_local_send). The bytes should hold whole commands: what is
// left over (a command cut off, or anything after a swap, which can't wait
// for the VSync here) is dropped and logged. Refused, logged, while a host
// list or stream command is still arriving.
void dispatch_run_local(const uint8_t *bytes, size_t n);

// Whether a host list or stream command is halfway through (its items or
// data still arriving): nothing else may change the mode until it ends.
bool dispatch_mid_command(void);

// Acts on a resync pulse (rxq_resync), if one came: drops the bytes received
// before it and abandons a list or stream command cut off by it (logged).
// dispatch_run does this itself between commands; comm_core_run calls it
// when the dispatcher doesn't run (demo).
void dispatch_resync(void);

// Trace: print every command run (opcode, name, parameter bytes) to stdout,
// so you can see what the host sends. No-ops and list items are not printed.
// Off by default.
void dispatch_set_trace(bool on);
