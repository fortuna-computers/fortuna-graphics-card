#include "uart_queue.h"

#include <assert.h>
#include <stdatomic.h>

static_assert((UART_QUEUE_SIZE & (UART_QUEUE_SIZE - 1)) == 0,
              "UART_QUEUE_SIZE must be a power of two");

// Same scheme as rx_queue.c: head and tail count bytes forever; the producer
// writes head, the consumer writes tail.
static uint8_t buffer[UART_QUEUE_SIZE];
static atomic_size_t head;
static atomic_size_t tail;
static atomic_uint_least32_t dropped;

void uartq_reset(void)
{
    atomic_store(&head, 0);
    atomic_store(&tail, 0);
    atomic_store(&dropped, 0);
}

void uartq_push(uint8_t byte)
{
    size_t h = atomic_load_explicit(&head, memory_order_relaxed);
    size_t t = atomic_load_explicit(&tail, memory_order_acquire);
    if (h - t >= UART_QUEUE_SIZE) {
        atomic_fetch_add_explicit(&dropped, 1, memory_order_relaxed);
        return;
    }
    buffer[h % UART_QUEUE_SIZE] = byte;
    atomic_store_explicit(&head, h + 1, memory_order_release);
}

size_t uartq_take(uint8_t *dst, size_t max)
{
    size_t h = atomic_load_explicit(&head, memory_order_acquire);
    size_t t = atomic_load_explicit(&tail, memory_order_relaxed);
    size_t n = h - t < max ? h - t : max;
    for (size_t i = 0; i < n; i++)
        dst[i] = buffer[(t + i) % UART_QUEUE_SIZE];
    atomic_store_explicit(&tail, t + n, memory_order_release);
    return n;
}

uint32_t uartq_take_dropped(void)
{
    return atomic_exchange_explicit(&dropped, 0, memory_order_relaxed);
}
