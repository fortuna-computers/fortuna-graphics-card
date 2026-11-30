// RAM map (task 5.3): Ctrl+Shift+F12 shows a box in the middle of the screen
// with a bar of where the card's RAM goes, piled up by use (not by address),
// used parts first and the free memory black at the end, and a legend in KB.
// Any key press closes it.
//
// It runs on Core 1 (input and video), so it opens whatever Core 0 is doing:
// terminal, graphics commands, the demo or an application on the card. It
// is a video overlay (framebuffer box_overlay.h): the pixels are never
// touched and Core 0 keeps running underneath. The keys it takes (the opening
// key and the press that closes it, with their releases) never reach Core 0;
// everything else goes through. The figures are taken once, when it opens
// (also printed on stdout).
#pragma once

#include "framebuffer/framebuffer.h"
#include "sysinfo/sysinfo.h"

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
    MEMMAP_WIDTH = 280,
    MEMMAP_HEIGHT = 84,
};

// The pile, from the platform's figures and what the shared code knows:
// the framebuffer's bytes and the slot memory arena (its size and the bytes
// in blocks). The heap's other uses are heap_used minus framebuffer and
// arena; where heap_used isn't measured (0), they count as nothing.
void memmap_parts(const SysMemory *memory, uint32_t framebuffer, uint32_t arena,
                  uint32_t arena_used, MemmapPart parts[MEMMAP_PARTS]);

// Core 1, the input core, for every key event (modifiers: INPUT_MOD_*, as
// held then). Opens the map on Ctrl+Shift+F12 over fb's screen, closes it on
// any key press. Returns true when the event belongs to the map and must not
// be passed on.
bool memmap_key(Framebuffer *fb, uint8_t hid, bool pressed, uint8_t modifiers);

bool memmap_is_open(void);

// Closes the map, if open, and forgets the keys it held (input start).
void memmap_reset(void);
