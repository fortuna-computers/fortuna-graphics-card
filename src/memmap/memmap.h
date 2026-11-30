// RAM map (task 5.3): Ctrl+Shift+F12, in terminal mode, graphics mode or
// the demo, shows a box in the middle of the screen with a bar of where the
// card's RAM goes, piled up by use (not by address), and a legend in KB. The
// pixels under the box are saved first and put back when it closes. Any key
// press closes it.
//
// While it is open the card stands still (comm_core): host commands and
// UART bytes wait in their queues, the demo is paused, and keys and mouse go
// nowhere but here. The figures are taken once, when it opens (also printed
// on stdout).
#pragma once

#include "framebuffer/framebuffer.h"
#include "input/input_core.h"
#include "sysinfo/sysinfo.h"

#include <stddef.h>
#include <stdint.h>

// One use of the RAM, a segment of the bar.
typedef struct {
    const char *name;
    uint8_t color;
    uint32_t bytes;
} MemmapPart;

enum {
    MEMMAP_PARTS = 7,   // program, stacks, framebuffer, images+fonts, other heap, then the free
                        // memory, black: slots free, free heap
    MEMMAP_WIDTH = 276,
    MEMMAP_HEIGHT = 84,
};

// The pile, from the platform's figures and what the shared code knows:
// the framebuffer's bytes and the slot memory arena (its size and free
// bytes). The heap's other uses are heap_used minus those two; where
// heap_used isn't measured (0), they count as nothing.
void memmap_parts(const SysMemory *memory, uint32_t framebuffer, uint32_t arena,
                  uint32_t arena_free, MemmapPart parts[MEMMAP_PARTS]);

// Whether ev is the key that opens the map: Ctrl+Shift+F12 pressed.
bool memmap_is_key(const InputEvent *ev);

// Saves the pixels under the box and draws it on the buffer on screen.
// Returns false, after logging, when there is no memory for the saved
// pixels (the map stays closed).
bool memmap_open(Framebuffer *fb);

bool memmap_is_open(void);

// An input event while open: a key press closes the map (pixels restored);
// everything else is dropped.
void memmap_input(const InputEvent *ev);

// Forgets an open map without touching the pixels (the card starting over).
void memmap_reset(void);
