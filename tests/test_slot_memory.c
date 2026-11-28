// Slot memory (task 6.8): the arena, first-fit allocation, merging of free
// gaps and defragmentation, which moves blocks and updates their owners.
#include "check.h"

#include "framebuffer/slot_memory.h"

#include <stdint.h>
#include <string.h>

enum { BUDGET = FORTUNA_SLOT_BUDGET };

static void fill(void *block, size_t size, uint8_t seed)
{
    uint8_t *p = block;
    for (size_t i = 0; i < size; i++)
        p[i] = (uint8_t)(seed + i * 7);
}

static bool holds(const void *block, size_t size, uint8_t seed)
{
    const uint8_t *p = block;
    for (size_t i = 0; i < size; i++)
        if (p[i] != (uint8_t)(seed + i * 7))
            return false;
    return true;
}

static bool aligned(const void *p)
{
    return (uintptr_t)p % alignof(max_align_t) == 0;
}

static void test_empty_arena(void)
{
    CHECK(slot_memory_claim());
    CHECK(slot_available() == BUDGET && slot_largest_free() == BUDGET);
    CHECK(!slot_memory_claim());   // claimed twice
    slot_defragment();             // nothing to move
    CHECK(slot_largest_free() == BUDGET);
    slot_memory_release();
}

static void test_bad_requests(void)
{
    CHECK(slot_memory_claim());
    void *a = nullptr;
    CHECK(!slot_alloc(&a, 0) && a == nullptr);
    CHECK(!slot_alloc(&a, BUDGET + 1) && a == nullptr);
    CHECK(!slot_alloc(&a, SIZE_MAX) && a == nullptr);
    CHECK(slot_alloc(&a, 10));
    void *held = a;
    CHECK(!slot_alloc(&a, 10) && a == held);   // the owner already holds a block
    void *stranger = (uint8_t *)a + 16;
    slot_free(&stranger);                      // not a block of this owner: ignored
    CHECK(stranger != nullptr && slot_available() < BUDGET);
    slot_free(&a);
    CHECK(a == nullptr && slot_available() == BUDGET);
    slot_free(&a);                             // already empty
    slot_memory_release();
}

// The whole budget fits in one block, and then nothing else does.
static void test_full(void)
{
    CHECK(slot_memory_claim());
    void *all = nullptr, *more = nullptr;
    CHECK(slot_alloc(&all, BUDGET));
    CHECK(slot_available() == 0 && slot_largest_free() == 0);
    CHECK(!slot_alloc(&more, 1));
    slot_defragment();   // no gap
    CHECK(slot_available() == 0);
    slot_free(&all);
    CHECK(slot_largest_free() == BUDGET);
    slot_memory_release();
}

// Freed neighbors merge back into one gap, in either order.
static void test_merging(void)
{
    CHECK(slot_memory_claim());
    void *a = nullptr, *b = nullptr, *c = nullptr;
    CHECK(slot_alloc(&a, 100) && slot_alloc(&b, 200) && slot_alloc(&c, 300));
    slot_free(&b);
    slot_free(&a);
    slot_free(&c);
    CHECK(slot_available() == BUDGET && slot_largest_free() == BUDGET);
    CHECK(slot_alloc(&a, 100) && slot_alloc(&b, 200) && slot_alloc(&c, 300));
    slot_free(&a);
    slot_free(&c);
    slot_free(&b);
    CHECK(slot_largest_free() == BUDGET);
    slot_memory_release();
}

// A gap left by a freed block is reused first.
static void test_first_fit(void)
{
    CHECK(slot_memory_claim());
    void *a = nullptr, *b = nullptr, *c = nullptr, *d = nullptr;
    CHECK(slot_alloc(&a, 64) && slot_alloc(&b, 256) && slot_alloc(&c, 64));
    void *old_b = b;
    slot_free(&b);
    CHECK(slot_alloc(&d, 100));
    CHECK(d == old_b);
    slot_free(&a);
    slot_free(&c);
    slot_free(&d);
    slot_memory_release();
}

static void test_defragment(void)
{
    CHECK(slot_memory_claim());
    enum { N = 6 };
    static const size_t sizes[N] = { 1, 3000, 17, 40000, 5, 999 };
    void *blocks[N] = { 0 };
    for (int i = 0; i < N; i++) {
        CHECK(slot_alloc(&blocks[i], sizes[i]));
        CHECK(aligned(blocks[i]));
        fill(blocks[i], sizes[i], (uint8_t)i);
    }
    void *first = blocks[0];
    slot_free(&blocks[1]);
    slot_free(&blocks[3]);
    size_t available = slot_available();
    CHECK(slot_largest_free() < available);
    void *big = nullptr;
    CHECK(!slot_alloc(&big, available));   // fits in total, not in one gap

    slot_defragment();
    CHECK(slot_largest_free() == slot_available());
    CHECK(slot_available() > available);   // the gaps' headers became free bytes
    CHECK(blocks[0] == first);             // already in place
    for (int i = 0; i < N; i++)
        if (blocks[i] != nullptr) {
            CHECK(aligned(blocks[i]));
            CHECK(holds(blocks[i], sizes[i], (uint8_t)i));
        }
    CHECK((uint8_t *)blocks[2] < (uint8_t *)blocks[4] && (uint8_t *)blocks[4] < (uint8_t *)blocks[5]);
    CHECK(slot_alloc(&big, slot_largest_free()));
    CHECK(slot_available() == 0);

    slot_free(&big);
    for (int i = 0; i < N; i++)
        slot_free(&blocks[i]);
    CHECK(slot_largest_free() == BUDGET);
    slot_memory_release();
}

// Many blocks freed and allocated in a scrambled order, then compacted:
// every block keeps its contents.
static void test_churn(void)
{
    CHECK(slot_memory_claim());
    enum { N = 200 };
    void *blocks[N] = { 0 };
    size_t sizes[N];
    uint8_t seeds[N];
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < N; i++) {
            int k = (i * 37 + round * 11) % N;
            if (blocks[k] != nullptr && (k + round) % 3 == 0) {
                slot_free(&blocks[k]);
            } else if (blocks[k] == nullptr) {
                sizes[k] = (size_t)(k * 13 + round * 101) % 1500 + 1;
                CHECK(slot_alloc(&blocks[k], sizes[k]));
                seeds[k] = (uint8_t)(k + round);
                fill(blocks[k], sizes[k], seeds[k]);
            }
        }
        slot_defragment();
        CHECK(slot_largest_free() == slot_available());
        bool kept = true;
        for (int k = 0; k < N; k++)
            if (blocks[k] != nullptr)
                kept &= holds(blocks[k], sizes[k], seeds[k]);
        CHECK(kept);
    }
    for (int k = 0; k < N; k++)
        slot_free(&blocks[k]);
    CHECK(slot_largest_free() == BUDGET);
    slot_memory_release();
}

// The arena is given back only once it is empty; without one, nothing fits.
static void test_release(void)
{
    void *a = nullptr;
    CHECK(!slot_alloc(&a, 10));   // no arena
    CHECK(slot_available() == 0 && slot_largest_free() == 0);
    CHECK(slot_memory_claim());
    CHECK(slot_alloc(&a, 10));
    slot_memory_release();        // a block is held: kept
    CHECK(slot_available() == slot_largest_free() && slot_available() < BUDGET);
    slot_free(&a);
    slot_memory_release();
    CHECK(slot_available() == 0);
}

int main(void)
{
    test_empty_arena();
    test_bad_requests();
    test_full();
    test_merging();
    test_first_fit();
    test_defragment();
    test_churn();
    test_release();
    return check_exit_code();
}
