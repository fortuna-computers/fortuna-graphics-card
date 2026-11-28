#include "events.h"

#include "comm_lock.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static_assert(FORTUNA_EVENT_QUEUE_SIZE > 0, "FORTUNA_EVENT_QUEUE_SIZE must be positive");

typedef struct {
    uint8_t len;
    uint8_t bytes[EVENT_MAX_SIZE];
} Event;

// Ring of queued events; guarded by comm_lock.
static Event queue[FORTUNA_EVENT_QUEUE_SIZE];
static size_t first;
static size_t count;
static uint32_t dropped;

// The event being streamed out. Only the transport (the consumer) touches it,
// so it needs no lock: an event, once started, is always sent whole.
static Event sending;
static size_t sent;

void events_reset(void)
{
    comm_lock();
    first = 0;
    count = 0;
    dropped = 0;
    sending.len = 0;
    sent = 0;
    comm_unlock();
}

bool event_push(const uint8_t *bytes, size_t len)
{
    if (len == 0 || len > EVENT_MAX_SIZE) {
        fprintf(stderr, "comm: event of %zu bytes rejected (1..%d)\n", len, EVENT_MAX_SIZE);
        return false;
    }
    comm_lock();
    if (count == FORTUNA_EVENT_QUEUE_SIZE) {
        first = (first + 1) % FORTUNA_EVENT_QUEUE_SIZE;
        count--;
        dropped++;
    }
    Event *slot = &queue[(first + count) % FORTUNA_EVENT_QUEUE_SIZE];
    slot->len = (uint8_t)len;
    memcpy(slot->bytes, bytes, len);
    count++;
    comm_unlock();
    return true;
}

uint8_t event_stream_next(void)
{
    if (sent == sending.len) {
        comm_lock();
        if (count == 0) {
            comm_unlock();
            return EVENT_IDLE;
        }
        sending = queue[first];
        first = (first + 1) % FORTUNA_EVENT_QUEUE_SIZE;
        count--;
        comm_unlock();
        sent = 0;
    }
    return sending.bytes[sent++];
}

bool events_pending(void)
{
    comm_lock();
    bool pending = count > 0 || sent < sending.len;
    comm_unlock();
    return pending;
}

uint32_t events_take_dropped(void)
{
    comm_lock();
    uint32_t n = dropped;
    dropped = 0;
    comm_unlock();
    return n;
}
