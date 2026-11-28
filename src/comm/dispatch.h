// Bytecode dispatcher: runs the complete commands waiting in the receive
// queue (protocol.md). Only the commands implemented so far are in its table;
// an unknown opcode's byte is skipped, and each run of skipped bytes is
// logged once.
#pragma once

#define PROTOCOL_VERSION 1

// Runs every command that has fully arrived; a partial one waits for the
// rest of its bytes.
void dispatch_run(void);

// Trace: print every command run (opcode, name, parameter bytes) to stdout,
// so you can see what the host sends. No-ops are not printed. Off by default.
void dispatch_set_trace(bool on);
