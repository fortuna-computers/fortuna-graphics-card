// Shared heart of the communication module: what every transport (Pico SPI,
// SDL TCP, test, WebAssembly) calls. Transports only move bytes; queues,
// dispatcher, event stream and pin levels all live in shared code.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stddef.h>
#include <stdint.h>

// Empties both queues and sets the framebuffer the commands draw into
// (startup, tests). Returns false, after logging why, if fb is null.
bool comm_core_init(Framebuffer *fb);

// One SPI byte time: stores the byte the host sent (MOSI) and returns the
// byte to send back (MISO): the next event-stream byte, or 0xFF when idle.
uint8_t comm_spi_exchange(uint8_t mosi);

// Bytes from the UART (any thread or interrupt that is the UART's only
// producer). Queued for the terminal; dropped (and logged) in graphics mode.
void comm_uart_received(const uint8_t *data, size_t n);

// Pin levels. busy: the receive queue is at least 75% full. irq: an event is
// waiting to be sent.
bool comm_busy(void);
bool comm_irq(void);

// Moves input events (mouse) into the event queue, runs the complete
// commands waiting in the receive queue, and logs bytes or events dropped
// since the last call (overflow must not pass silently).
void comm_core_run(void);
