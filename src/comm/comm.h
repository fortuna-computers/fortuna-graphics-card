// Communication virtual module: brings host bytes in and sends events out.
// One transport per platform, chosen at build time; each only moves bytes
// through comm_core.h, so all protocol logic is shared.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stddef.h>
#include <stdint.h>

// Starts the transport with empty queues; drawing commands draw into fb.
// Returns false, after logging why, if it cannot start.
bool comm_init(Framebuffer *fb);

// Core 0 work, called in a loop: moves bytes if the transport polls, then
// runs the commands that have arrived.
void comm_poll(void);

void comm_stop(void);

// UART TX: bytes for the remote computer (the terminal's keys and answers).
// Each platform sends them on its serial line; with nothing connected
// (emulators) they are dropped.
void comm_uart_write(const uint8_t *data, size_t n);

// UART speed (8N1 stays), from the setup menu; the bytes already written go
// out at the old speed first. Pico: the UART's divider; SDL emulator: the
// pacing of the TCP line (its --baud sets the menu's speed at start); test and
// WebAssembly: only remembered. Returns false, after logging why, for a
// speed the platform can't do.
bool comm_uart_set_baud(uint32_t baud);

// Shared (comm_core.c), not per platform: enters terminal mode, as a card
// does at power-up. Call after comm_init. Returns false, after logging why,
// if the terminal can't start (the card stays in graphics mode).
bool comm_start_terminal(void);
