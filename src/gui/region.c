#include "region.h"

#include <stdio.h>

static int max_int(int a, int b) { return a > b ? a : b; }
static int min_int(int a, int b) { return a < b ? a : b; }

FbRect rect_intersect(FbRect a, FbRect b)
{
    FbRect r = {
        (int16_t)max_int(a.left, b.left), (int16_t)max_int(a.top, b.top),
        (int16_t)min_int(a.right, b.right), (int16_t)min_int(a.bottom, b.bottom),
    };
    return rect_empty(r) ? (FbRect){} : r;
}

void region_set(Region *r, FbRect box)
{
    r->count = 0;
    if (!rect_empty(box))
        r->boxes[r->count++] = box;
}

FbRect region_bounds(const Region *r)
{
    if (r->count == 0)
        return (FbRect){};
    FbRect b = r->boxes[0];
    for (int i = 1; i < r->count; i++) {
        const FbRect *x = &r->boxes[i];
        b = (FbRect){ (int16_t)min_int(b.left, x->left), (int16_t)min_int(b.top, x->top),
                      (int16_t)max_int(b.right, x->right), (int16_t)max_int(b.bottom, x->bottom) };
    }
    return b;
}

// Two boxes that share a whole edge become one, covering exactly the same
// area.
static bool try_merge(FbRect *a, const FbRect *b)
{
    if (a->top == b->top && a->bottom == b->bottom
        && (a->right == b->left || b->right == a->left)) {
        a->left = (int16_t)min_int(a->left, b->left);
        a->right = (int16_t)max_int(a->right, b->right);
        return true;
    }
    if (a->left == b->left && a->right == b->right
        && (a->bottom == b->top || b->bottom == a->top)) {
        a->top = (int16_t)min_int(a->top, b->top);
        a->bottom = (int16_t)max_int(a->bottom, b->bottom);
        return true;
    }
    return false;
}

static void remove_box(Region *r, int i)
{
    r->boxes[i] = r->boxes[--r->count];
}

// Merges neighbours until no pair shares an edge. Lossless.
static void coalesce(Region *r)
{
    bool merged = true;
    while (merged) {
        merged = false;
        for (int i = 0; i < r->count; i++)
            for (int j = i + 1; j < r->count; j++)
                if (try_merge(&r->boxes[i], &r->boxes[j])) {
                    remove_box(r, j);
                    merged = true;
                    j--;
                }
    }
}

static long area(FbRect b)
{
    return (long)(b.right - b.left) * (b.bottom - b.top);
}

// Makes room for one more box: merges, or else drops the smallest box.
// Returns false when area was dropped.
static bool make_room(Region *r)
{
    coalesce(r);
    if (r->count < GUI_REGION_BOXES)
        return true;
    int smallest = 0;
    for (int i = 1; i < r->count; i++)
        if (area(r->boxes[i]) < area(r->boxes[smallest]))
            smallest = i;
    remove_box(r, smallest);
    return false;
}

static bool add(Region *r, FbRect box)
{
    bool kept = true;
    if (r->count == GUI_REGION_BOXES)
        kept = make_room(r);
    r->boxes[r->count++] = box;
    return kept;
}

bool region_subtract(Region *r, FbRect cut)
{
    // The pieces go into a second region, then back: a box cut in its
    // middle becomes up to four (above, below, left, right of the cut).
    static Region out;
    out.count = 0;
    bool kept = true;
    for (int i = 0; i < r->count; i++) {
        FbRect b = r->boxes[i];
        FbRect overlap = rect_intersect(b, cut);
        if (rect_empty(overlap)) {
            kept &= add(&out, b);
            continue;
        }
        if (b.top < overlap.top)
            kept &= add(&out, (FbRect){ b.left, b.top, b.right, overlap.top });
        if (overlap.bottom < b.bottom)
            kept &= add(&out, (FbRect){ b.left, overlap.bottom, b.right, b.bottom });
        if (b.left < overlap.left)
            kept &= add(&out, (FbRect){ b.left, overlap.top, overlap.left, overlap.bottom });
        if (overlap.right < b.right)
            kept &= add(&out, (FbRect){ overlap.right, overlap.top, b.right, overlap.bottom });
    }
    *r = out;
    if (!kept)
        fprintf(stderr, "gui: region needs more than %d rectangles; some area dropped\n",
                GUI_REGION_BOXES);
    return kept;
}
