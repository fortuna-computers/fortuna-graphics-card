#include "slot_memory.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef FORTUNA_SLOT_BUDGET
#define FORTUNA_SLOT_BUDGET 0
#endif

// Each block starts with its size, so slot_free can keep `used` right.
typedef struct {
    size_t size;
    max_align_t align;   // the caller's data starts here, aligned
} Block;

static size_t used;

static Block *block_of(void *data)
{
    return (Block *)((char *)data - offsetof(Block, align));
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
    if (FORTUNA_SLOT_BUDGET > 0 && size > (size_t)FORTUNA_SLOT_BUDGET - used) {
        fprintf(stderr, "framebuffer: slot memory full: %zu bytes asked, %zu of %zu free\n",
                size, (size_t)FORTUNA_SLOT_BUDGET - used, (size_t)FORTUNA_SLOT_BUDGET);
        return false;
    }
    Block *b = size <= SIZE_MAX - sizeof(Block) ? malloc(offsetof(Block, align) + size) : nullptr;
    if (b == nullptr) {
        fprintf(stderr, "framebuffer: out of memory for a %zu-byte slot block\n", size);
        return false;
    }
    b->size = size;
    used += size;
    *owner = &b->align;
    return true;
}

void slot_free(void **owner)
{
    if (*owner == nullptr)
        return;
    Block *b = block_of(*owner);
    used -= b->size;
    free(b);
    *owner = nullptr;
}

size_t slot_used(void)
{
    return used;
}
