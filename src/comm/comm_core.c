#include "comm_core.h"

#include "dispatch.h"
#include "events.h"
#include "rx_queue.h"

#include <stdio.h>

void comm_core_reset(void)
{
    rxq_reset();
    events_reset();
}

uint8_t comm_spi_exchange(uint8_t mosi)
{
    rxq_push(mosi);
    return event_stream_next();
}

bool comm_busy(void)
{
    return rxq_busy();
}

bool comm_irq(void)
{
    return events_pending();
}

void comm_core_run(void)
{
    dispatch_run();

    uint32_t lost_bytes = rxq_take_dropped();
    if (lost_bytes > 0)
        fprintf(stderr, "comm: receive queue full, %lu bytes dropped (host ignored busy?)\n",
                (unsigned long)lost_bytes);
    uint32_t lost_events = events_take_dropped();
    if (lost_events > 0)
        fprintf(stderr, "comm: event queue full, %lu oldest events dropped\n",
                (unsigned long)lost_events);
}
