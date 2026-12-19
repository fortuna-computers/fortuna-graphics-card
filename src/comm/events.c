#include "events.h"

#include "bytes.h"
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

// Keeps the events for which keep() is true, in order, and closes the gaps.
// The write position never passes the read position, so it works in place.
typedef bool KeepFn(const uint8_t *event, size_t len, const void *context);

// Returns how many events were removed.
static int filter(KeepFn *keep, const void *context)
{
    size_t read = 0, write = 0;
    int removed = 0;
    // Static: EVENT_MAX_SIZE is 243, too much for core 0's 4 KB stack on
    // every event_push; comm_lock (held by the callers) guards it.
    static uint8_t event[EVENT_MAX_SIZE];
    while (read < used) {
        size_t len = ring_at(read);
        for (size_t i = 0; i < len; i++)
            event[i] = ring_at(read + 1 + i);
        if (keep(event, len, context)) {
            if (write != read) {
                ring[(head + write) % FORTUNA_EVENT_QUEUE_BYTES] = (uint8_t)len;
                for (size_t i = 0; i < len; i++)
                    ring[(head + write + 1 + i) % FORTUNA_EVENT_QUEUE_BYTES] = event[i];
            }
            write += 1 + len;
        } else {
            removed++;
        }
        read += 1 + len;
    }
    used = write;
    return removed;
}

static bool has_window(const uint8_t *event)
{
    return event[0] != EVENT_INFO && event[0] != EVENT_ECHO && event[0] != EVENT_SCREENSHOT;
}

static uint16_t window_of(const uint8_t *event)
{
    return get_u16(&event[2]);
}

// Drops the first event that isn't an Expose, if any (context: a flag
// telling whether one was found).
static bool keep_all_but_first_other(const uint8_t *event, size_t len, const void *context)
{
    (void)len;
    bool *found = (bool *)context;
    if (*found || event[0] == EVENT_EXPOSE)
        return true;
    *found = true;
    return false;
}

static bool keep_other_windows(const uint8_t *event, size_t len, const void *context)
{
    (void)len;
    return !has_window(event) || window_of(event) != *(const uint16_t *)context;
}

static bool keep_other_exposes(const uint8_t *event, size_t len, const void *context)
{
    (void)len;
    return event[0] != EVENT_EXPOSE || window_of(event) != *(const uint16_t *)context;
}

// Makes room for one event: the oldest that isn't an Expose goes, else the
// oldest Expose (logged: a window misses a repaint).
static void drop_one(void)
{
    bool found = false;
    filter(keep_all_but_first_other, &found);
    if (!found) {
        fprintf(stderr, "comm: event queue full of Exposes; the oldest is lost\n");
        pop_oldest(nullptr);
    }
    dropped++;
}

bool event_push(const uint8_t *bytes, size_t len)
{
    if (len < 2 || len > EVENT_MAX_SIZE) {
        fprintf(stderr, "comm: event of %zu bytes rejected (2..%d)\n", len, EVENT_MAX_SIZE);
        return false;
    }
    comm_lock();
    while (FORTUNA_EVENT_QUEUE_BYTES - used < 1 + len)
        drop_one();
    size_t tail = (head + used) % FORTUNA_EVENT_QUEUE_BYTES;
    ring[tail] = (uint8_t)len;
    for (size_t i = 0; i < len; i++)
        ring[(tail + 1 + i) % FORTUNA_EVENT_QUEUE_BYTES] = bytes[i];
    used += 1 + len;
    comm_unlock();
    return true;
}

size_t events_room(void)
{
    comm_lock();
    size_t room = FORTUNA_EVENT_QUEUE_BYTES - used;
    for (size_t at = 0; at < used; at += 1 + ring_at(at))
        if (ring_at(at + 1) != EVENT_EXPOSE)
            room += 1 + ring_at(at);
    comm_unlock();
    return room;
}

void events_drop_window(uint16_t window)
{
    comm_lock();
    filter(keep_other_windows, &window);
    comm_unlock();
}

int events_drop_exposes(uint16_t window)
{
    comm_lock();
    int n = filter(keep_other_exposes, &window);
    comm_unlock();
    return n;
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
