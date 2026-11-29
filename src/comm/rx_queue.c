#include "rx_queue.h"

#include <assert.h>
#include <stdatomic.h>

// head and tail wrap at SIZE_MAX; the slot (count % size) only stays
// continuous across that wrap when the size divides 2^N.
static_assert(FORTUNA_SPI_QUEUE_SIZE > 0
                  && (FORTUNA_SPI_QUEUE_SIZE & (FORTUNA_SPI_QUEUE_SIZE - 1)) == 0,
              "FORTUNA_SPI_QUEUE_SIZE must be a power of two");

// head and tail count bytes forever (wrapping as size_t); the slot is the
// count modulo the size. The producer writes head, the consumer writes tail.
static uint8_t buffer[FORTUNA_SPI_QUEUE_SIZE];
static atomic_size_t head;
static atomic_size_t tail;
static atomic_uint_least32_t dropped;
// The head when the last resync came, plus 1; 0 = none pending. One atomic
// so a second pulse before the consumer looks can't be half seen.
static atomic_size_t resync_mark;

void rxq_reset(void)
{
    atomic_store(&head, 0);
    atomic_store(&tail, 0);
    atomic_store(&dropped, 0);
    atomic_store(&resync_mark, 0);
}

void rxq_push(uint8_t byte)
{
    size_t h = atomic_load_explicit(&head, memory_order_relaxed);
    size_t t = atomic_load_explicit(&tail, memory_order_acquire);
    if (h - t >= FORTUNA_SPI_QUEUE_SIZE) {
        atomic_fetch_add_explicit(&dropped, 1, memory_order_relaxed);
        return;
    }
    buffer[h % FORTUNA_SPI_QUEUE_SIZE] = byte;
    atomic_store_explicit(&head, h + 1, memory_order_release);
}

size_t rxq_count(void)
{
    size_t h = atomic_load_explicit(&head, memory_order_acquire);
    size_t t = atomic_load_explicit(&tail, memory_order_relaxed);
    size_t mark = atomic_load_explicit(&resync_mark, memory_order_acquire);
    if (mark != 0)   // bytes after a pending resync stay hidden
        h = mark - 1;
    return h - t;
}

uint8_t rxq_peek(size_t offset)
{
    assert(offset < rxq_count());
    size_t t = atomic_load_explicit(&tail, memory_order_relaxed);
    return buffer[(t + offset) % FORTUNA_SPI_QUEUE_SIZE];
}

void rxq_drop(size_t n)
{
    assert(n <= rxq_count());
    size_t t = atomic_load_explicit(&tail, memory_order_relaxed);
    atomic_store_explicit(&tail, t + n, memory_order_release);
}

void rxq_resync(void)
{
    size_t h = atomic_load_explicit(&head, memory_order_relaxed);
    atomic_store_explicit(&resync_mark, h + 1, memory_order_release);
}

bool rxq_take_resync(size_t *dropped_bytes)
{
    size_t mark = atomic_exchange_explicit(&resync_mark, 0, memory_order_acquire);
    if (mark == 0)
        return false;
    size_t t = atomic_load_explicit(&tail, memory_order_relaxed);
    size_t n = mark - 1 - t;   // the consumer never reads past the mark, so t <= mark - 1
    atomic_store_explicit(&tail, mark - 1, memory_order_release);
    *dropped_bytes = n;
    return true;
}

bool rxq_busy(void)
{
    return rxq_count() >= RXQ_BUSY_LEVEL;
}

uint32_t rxq_take_dropped(void)
{
    return atomic_exchange_explicit(&dropped, 0, memory_order_relaxed);
}
