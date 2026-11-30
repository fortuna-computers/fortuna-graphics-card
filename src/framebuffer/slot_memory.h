// Slot memory: where uploaded images and fonts keep their data.
//
// One contiguous arena, taken from the heap after the framebuffer: at start
// and after every mode switch (slots are emptied then, so the arena can be
// given back while the framebuffer is reallocated). Blocks are allocated
// first-fit inside it.
//
// Each block has one owner: the pointer variable that holds it (e.g. an
// image slot's entry). The arena remembers the owner, so slot_defragment
// can move a block and update the owner's pointer; nothing else may keep a
// copy of the pointer across commands.
//
// Arena size: FORTUNA_SLOT_BUDGET bytes when set (the emulators: a Pico 2's
// free memory, so an upload that would not fit on the card fails there
// too); otherwise (the Pico) the largest block malloc can give, minus
// FORTUNA_HEAP_RESERVE bytes left for other mallocs.
#pragma once

#include <stddef.h>

// Takes the arena from the heap. No arena may be held. Returns false, after
// logging, when the heap has no room for one (every slot_alloc then fails).
bool slot_memory_claim(void);

// Gives the arena back to the heap (before the framebuffer is reallocated).
// Every block must have been freed; if not, logs and keeps the arena.
void slot_memory_release(void);

// Allocates size bytes (contents undefined) into *owner, which must be null.
// Returns false, after logging, when size is 0, no free gap is big enough
// or there is no arena; *owner stays null.
bool slot_alloc(void **owner, size_t size);

// Frees *owner's block (if any) and sets *owner to null.
void slot_free(void **owner);

// Bytes free in the arena, as the info query reports them: the sum of what
// each free gap could hold. slot_largest_free is the biggest single
// slot_alloc that would succeed now; after slot_defragment the two match.
size_t slot_available(void);
size_t slot_largest_free(void);

// Any core (the RAM map reads them on Core 1): the arena's size, what it
// took from the heap (0 with no arena), and the bytes its blocks take,
// headers included.
void slot_memory_figures(size_t *size, size_t *used);

// Moves every block to the start of the arena, in address order, and points
// each owner at its block's new place, so the free memory becomes one gap.
// The framebuffer never moves (it is not in the arena).
void slot_defragment(void);
