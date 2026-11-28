// Bytecode dispatcher: runs the complete commands waiting in the receive
// queue (protocol.md). Only the commands implemented so far are in its table;
// an unknown opcode is logged and its byte skipped.
#pragma once

#define PROTOCOL_VERSION 1

// Runs every command that has fully arrived; a partial one waits for the
// rest of its bytes.
void dispatch_run(void);
