#include "events.h"

#include "comm_lock.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static_assert(FORTUNA_EVENT_QUEUE_BYTES > EVENT_MAX_SIZE,
              "FORTUNA_EVENT_QUEUE_BYTES must hold at least one event and its length byte");

// Ring of queued events, each stored as a length byte followed by its bytes
// (the length is internal: the host tells it from the type). Guarded by
// comm_lock.
static uint8_t ring[FORTUNA_EVENT_QUEUE_BYTES];
static size_t head;    // the oldest event's length byte
static size_t used;    // bytes in the ring, length bytes included
static uint32_t dropped;

// The event being streamed out. Only the transport (the consumer) touches it,
// so it needs no lock: an event, once started, is always sent whole.
static uint8_t sending[EVENT_MAX_SIZE];
static size_t sending_len;
static size_t sent;

static uint8_t ring_at(size_t offset)
{
    return ring[(head + offset) % FORTUNA_EVENT_QUEUE_BYTES];
}

// Copies the oldest event out (if out is not null) and removes it.
static size_t pop_oldest(uint8_t *out)
{
    size_t len = ring_at(0);
    if (out) {
        for (size_t i = 0; i < len; i++)
            out[i] = ring_at(1 + i);
    }
    head = (head + 1 + len) % FORTUNA_EVENT_QUEUE_BYTES;
    used -= 1 + len;
    return len;
}

void events_reset(void)
{
    comm_lock();
    head = 0;
    used = 0;
    dropped = 0;
    sending_len = 0;
    sent = 0;
    comm_unlock();
}

bool event_push(const uint8_t *bytes, size_t len)
{
    if (len < 2 || len > EVENT_MAX_SIZE) {
        fprintf(stderr, "comm: event of %zu bytes rejected (2..%d)\n", len, EVENT_MAX_SIZE);
        return false;
    }
    comm_lock();
    while (FORTUNA_EVENT_QUEUE_BYTES - used < 1 + len) {
        pop_oldest(nullptr);
        dropped++;
    }
    size_t tail = (head + used) % FORTUNA_EVENT_QUEUE_BYTES;
    ring[tail] = (uint8_t)len;
    for (size_t i = 0; i < len; i++)
        ring[(tail + 1 + i) % FORTUNA_EVENT_QUEUE_BYTES] = bytes[i];
    used += 1 + len;
    comm_unlock();
    return true;
}

uint8_t event_stream_next(void)
{
    if (sent == sending_len) {
        comm_lock();
        if (used == 0) {
            comm_unlock();
            return EVENT_IDLE;
        }
        sending_len = pop_oldest(sending);
        comm_unlock();
        sent = 0;
    }
    return sending[sent++];
}

bool events_pending(void)
{
    comm_lock();
    bool pending = used > 0 || sent < sending_len;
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
