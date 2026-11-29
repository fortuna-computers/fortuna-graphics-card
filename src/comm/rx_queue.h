// SPI receive queue: bytes from the host wait here until the dispatcher runs
// them. One producer (the transport, e.g. the SPI interrupt) and one consumer
// (the dispatcher), so it needs no lock.
//
// Size: FORTUNA_SPI_QUEUE_SIZE (CMake, 8 KB by default). Busy is reported at
// 75% so bytes already in flight still fit.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifndef FORTUNA_SPI_QUEUE_SIZE
#define FORTUNA_SPI_QUEUE_SIZE 8192
#endif

#define RXQ_BUSY_LEVEL (FORTUNA_SPI_QUEUE_SIZE * 3 / 4)

void rxq_reset(void);

// Producer side. A byte that does not fit is dropped and counted.
void rxq_push(uint8_t byte);

// Consumer side.
size_t rxq_count(void);
uint8_t rxq_peek(size_t offset);   // offset < rxq_count()
void rxq_drop(size_t n);           // n <= rxq_count()

bool rxq_busy(void);

// Resync (producer side, e.g. the resync pin's interrupt): every byte pushed
// so far that the consumer hasn't taken yet is to be dropped. Until the
// consumer calls rxq_take_resync, rxq_count only shows the bytes before the
// mark, so the dispatcher can't read past it.
void rxq_resync(void);

// Consumer side: if a resync was marked, drops the queued bytes before the
// mark, stores how many in *dropped and returns true.
bool rxq_take_resync(size_t *dropped);

// Bytes dropped because the queue was full, since the last call.
uint32_t rxq_take_dropped(void);
