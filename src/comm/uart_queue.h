// UART receive queue: bytes from the remote computer wait here until Core 0
// hands them to the terminal. One producer (the transport, e.g. the UART
// interrupt) and one consumer (comm_core_run), so it needs no lock.
//
// A serial line has no flow control here (doc/modules/communication.md): a
// byte that doesn't fit is dropped and counted, as a real UART would lose it.
#pragma once

#include <stddef.h>
#include <stdint.h>

enum { UART_QUEUE_SIZE = 4096 };   // power of two; ~0.35 s at 115200 baud

void uartq_reset(void);

// Producer side.
void uartq_push(uint8_t byte);

// Consumer side: moves up to max bytes into dst, returns how many.
size_t uartq_take(uint8_t *dst, size_t max);

// Bytes dropped because the queue was full, since the last call.
uint32_t uartq_take_dropped(void);
