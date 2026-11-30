#include "slot_memory.h"

#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef FORTUNA_SLOT_BUDGET
#define FORTUNA_SLOT_BUDGET 0
#endif
#ifndef FORTUNA_HEAP_RESERVE
#define FORTUNA_HEAP_RESERVE 16384
#endif

// The arena is a run of chunks, each a header followed by its data, in
// address order with no gaps between them. A free chunk has no owner.
typedef struct {
    size_t size;     // whole chunk, header included; a multiple of ALIGN
    void **owner;    // null: free
} Header;

enum {
    ALIGN = alignof(max_align_t),
    HEADER = (sizeof(Header) + ALIGN - 1) / ALIGN * ALIGN,
    MALLOC_PROBE_LIMIT = 1024 * 1024,   // more than any card's RAM
};

static uint8_t *arena;
static size_t arena_size;
// For slot_memory_figures, read from any core: kept up to date here rather
// than computed there, since walking the chunks while Core 0 changes them
// isn't safe. Bytes in blocks count their headers.
static atomic_size_t shown_size;
static atomic_size_t shown_used;

static size_t round_up(size_t n)
{
    return (n + ALIGN - 1) / ALIGN * ALIGN;
}

static Header *at(size_t offset)
{
    return (Header *)(arena + offset);
}

// Joins the free chunks that follow a free chunk into it.
static void merge_following(size_t offset)
{
    Header *h = at(offset);
    while (offset + h->size < arena_size && at(offset + h->size)->owner == nullptr)
        h->size += at(offset + h->size)->size;
}

// Largest block malloc can hand out right now, found by bisection: newlib
// has no direct query, and this costs about 20 malloc/free pairs.
static size_t largest_malloc(void)
{
    size_t low = 0;
    size_t high = MALLOC_PROBE_LIMIT;
    while (low < high) {
        size_t mid = low + (high - low + 1) / 2;
        void *block = malloc(mid);
        if (block != nullptr) {
            free(block);
            low = mid;
        } else {
            high = mid - 1;
        }
    }
    return low;
}

static size_t arena_size_wanted(void)
{
    if (FORTUNA_SLOT_BUDGET > 0)
        return HEADER + round_up(FORTUNA_SLOT_BUDGET);   // the budget is what the free chunk holds
    size_t largest = largest_malloc();
    return largest > FORTUNA_HEAP_RESERVE ? (largest - FORTUNA_HEAP_RESERVE) / ALIGN * ALIGN : 0;
}

bool slot_memory_claim(void)
{
    if (arena != nullptr) {
        fprintf(stderr, "framebuffer: slot memory claimed twice (bug)\n");
        return false;
    }
    size_t size = arena_size_wanted();
    if (size < HEADER + ALIGN || (arena = malloc(size)) == nullptr) {
        fprintf(stderr, "framebuffer: no heap left for slot memory (%zu bytes); uploads will fail\n",
                size);
        return false;
    }
    arena_size = size;
    *at(0) = (Header){ .size = size, .owner = nullptr };
    atomic_store(&shown_used, 0);
    atomic_store(&shown_size, size);
    printf("framebuffer: slot memory %zu bytes\n", size - HEADER);
    return true;
}

void slot_memory_release(void)
{
    if (arena == nullptr)
        return;
    merge_following(0);
    if (at(0)->owner != nullptr || at(0)->size != arena_size) {
        fprintf(stderr, "framebuffer: slot memory released while blocks are held (bug); kept\n");
        return;
    }
    free(arena);
    arena = nullptr;
    arena_size = 0;
    atomic_store(&shown_size, 0);
    atomic_store(&shown_used, 0);
}

bool slot_alloc(void **owner, size_t size)
{
    if (*owner != nullptr) {
        fprintf(stderr, "framebuffer: slot_alloc into an owner that holds a block (bug)\n");
        return false;
    }
    if (size == 0) {
        fprintf(stderr, "framebuffer: slot_alloc of 0 bytes\n");
        return false;
    }
    if (arena == nullptr) {
        fprintf(stderr, "framebuffer: no slot memory for a %zu-byte block\n", size);
        return false;
    }
    size_t need = size <= arena_size ? HEADER + round_up(size) : SIZE_MAX;
    for (size_t offset = 0; offset < arena_size; offset += at(offset)->size) {
        Header *h = at(offset);
        if (h->owner != nullptr)
            continue;
        merge_following(offset);
        if (h->size < need)
            continue;
        if (h->size - need >= HEADER + ALIGN) {   // split off the rest as a free chunk
            *at(offset + need) = (Header){ .size = h->size - need, .owner = nullptr };
            h->size = need;
        }
        h->owner = owner;
        *owner = arena + offset + HEADER;
        atomic_fetch_add(&shown_used, h->size);
        return true;
    }
    fprintf(stderr, "framebuffer: slot memory full: %zu bytes asked, %zu free, largest gap %zu\n",
            size, slot_available(), slot_largest_free());
    return false;
}

void slot_free(void **owner)
{
    if (*owner == nullptr)
        return;
    uint8_t *data = *owner;
    if (arena == nullptr || data < arena + HEADER || data >= arena + arena_size ||
        ((Header *)(data - HEADER))->owner != owner) {
        fprintf(stderr, "framebuffer: slot_free of %p, not a block of this owner (bug)\n",
                (void *)data);
        return;
    }
    size_t offset = (size_t)(data - HEADER - arena);
    atomic_fetch_sub(&shown_used, at(offset)->size);
    at(offset)->owner = nullptr;
    merge_following(offset);
    *owner = nullptr;
}

void slot_memory_figures(size_t *size, size_t *used)
{
    *size = atomic_load(&shown_size);
    *used = atomic_load(&shown_used);
}

size_t slot_available(void)
{
    size_t total = 0;
    for (size_t offset = 0; offset < arena_size; offset += at(offset)->size) {
        if (at(offset)->owner == nullptr) {
            merge_following(offset);
            total += at(offset)->size - HEADER;
        }
    }
    return total;
}

size_t slot_largest_free(void)
{
    size_t largest = 0;
    for (size_t offset = 0; offset < arena_size; offset += at(offset)->size) {
        if (at(offset)->owner == nullptr) {
            merge_following(offset);
            if (at(offset)->size - HEADER > largest)
                largest = at(offset)->size - HEADER;
        }
    }
    return largest;
}

void slot_defragment(void)
{
    if (arena == nullptr)
        return;
    size_t to = 0, moved = 0, moved_bytes = 0;
    for (size_t from = 0; from < arena_size;) {
        Header h = *at(from);   // a copy: moving may overwrite the original
        if (h.owner != nullptr) {
            if (from != to) {
                memmove(arena + to, arena + from, h.size);
                *h.owner = arena + to + HEADER;
                moved++;
                moved_bytes += h.size;
            }
            to += h.size;
        }
        from += h.size;
    }
    if (to < arena_size)
        *at(to) = (Header){ .size = arena_size - to, .owner = nullptr };
    printf("framebuffer: defragmented: %zu blocks moved (%zu bytes), %zu bytes free in one gap\n",
           moved, moved_bytes, slot_largest_free());
}
