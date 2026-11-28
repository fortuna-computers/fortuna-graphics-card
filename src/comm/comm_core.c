#include "comm_core.h"

#include "dispatch.h"
#include "events.h"
#include "fonts/fonts.h"
#include "framebuffer/slot_memory.h"
#include "images/images.h"
#include "input/input_core.h"
#include "input_events.h"
#include "rx_queue.h"

#include <stdio.h>

bool comm_core_init(Framebuffer *fb)
{
    if (fb == nullptr) {
        fprintf(stderr, "comm: no framebuffer to draw into\n");
        return false;
    }
    rxq_reset();
    events_reset();
    input_events_reset();
    dispatch_reset(fb);
    images_delete_all();   // a card starts with empty slots
    fonts_delete_all();
    slot_memory_release();
    slot_memory_claim();   // logs if the heap is full; the card still draws
    return true;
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
    input_events_forward();
    dispatch_run();

    uint32_t lost_bytes = rxq_take_dropped();
    if (lost_bytes > 0)
        fprintf(stderr, "comm: receive queue full, %lu bytes dropped (host ignored busy?)\n",
                (unsigned long)lost_bytes);
    uint32_t lost_input = input_take_dropped();
    if (lost_input > 0)
        fprintf(stderr, "comm: input queue full, %lu input events dropped\n",
                (unsigned long)lost_input);
    uint32_t lost_events = events_take_dropped();
    if (lost_events > 0)
        fprintf(stderr, "comm: event queue full, %lu oldest events dropped\n",
                (unsigned long)lost_events);
}
