// Regions: areas of the screen as lists of disjoint rectangles (FbRect,
// exclusive right and bottom edges), in no particular order. GUI mode uses
// them for what each window shows, and hands the target's region to the
// framebuffer's clip.
//
// A region holds at most GUI_REGION_BOXES rectangles. When cutting would
// need more, neighbours with a shared edge are merged first; if that isn't
// enough, the smallest rectangles are dropped. So a region never grows into
// area it doesn't have, but it can lose a little (CORNER_CASES.md).
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

enum { GUI_REGION_BOXES = 64 };

typedef struct {
    FbRect boxes[GUI_REGION_BOXES];
    int count;
} Region;

static inline bool rect_empty(FbRect r)
{
    return r.left >= r.right || r.top >= r.bottom;
}

static inline bool rect_contains(FbRect r, int x, int y)
{
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

// The overlap of a and b; empty (all zero) when they don't overlap.
FbRect rect_intersect(FbRect a, FbRect b);

// The region becomes box (or empty, for an empty box).
void region_set(Region *r, FbRect box);

// Removes cut from the region. Returns false, after logging, if some area
// had to be dropped for lack of room.
bool region_subtract(Region *r, FbRect cut);

// The smallest rectangle around the region; empty for an empty region.
FbRect region_bounds(const Region *r);
