// Slot memory: where uploaded images (and later fonts) keep their data.
//
// Each block has one owner: the pointer variable that holds it (e.g. an
// image slot's entry). The pool remembers the owner, so defragmentation
// (task 6.8) can move a block and update the owner's pointer; nothing else
// may keep a copy of the pointer across commands.
//
// The blocks come from malloc. A budget (FORTUNA_SLOT_BUDGET bytes, 0 = no
// budget) caps their total: the emulators set it to the free memory of a
// Pico 2, so an upload that would not fit on the card fails there too.
#pragma once

#include <stddef.h>

// Allocates size bytes (contents undefined) into *owner, which must be null.
// Returns false, after logging, when size is 0, the budget would be exceeded
// or malloc fails; *owner stays null.
bool slot_alloc(void **owner, size_t size);

// Frees *owner's block (if any) and sets *owner to null.
void slot_free(void **owner);

// Bytes held by all blocks now (emulator sysinfo subtracts them).
size_t slot_used(void);
