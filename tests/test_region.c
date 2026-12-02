// GUI mode's regions (src/gui/region.c, task 17.3): rectangles cut out of
// a region leave disjoint boxes covering exactly the rest; a region that
// runs out of boxes merges neighbours, then drops area, never gaining any.
#include "check.h"

#include "gui/region.h"

enum { W = 64, H = 48 };

// The region painted into a W x H grid: how many boxes cover each pixel.
static void paint(const Region *r, uint8_t grid[H][W])
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            grid[y][x] = 0;
    for (int i = 0; i < r->count; i++) {
        const FbRect *b = &r->boxes[i];
        CHECK(!rect_empty(*b));
        for (int y = b->top; y < b->bottom; y++)
            for (int x = b->left; x < b->right; x++)
                grid[y][x]++;
    }
}

static bool inside(FbRect b, int x, int y)
{
    return x >= b.left && x < b.right && y >= b.top && y < b.bottom;
}

static void test_rect_intersect(void)
{
    FbRect r = rect_intersect((FbRect){ 0, 0, 10, 10 }, (FbRect){ 5, -5, 20, 7 });
    CHECK(r.left == 5 && r.top == 0 && r.right == 10 && r.bottom == 7);
    CHECK(rect_empty(rect_intersect((FbRect){ 0, 0, 10, 10 }, (FbRect){ 10, 0, 20, 10 })));
}

// A hole in the middle leaves four boxes, exactly the rest; cuts that
// miss, or cover everything, behave.
static void test_subtract(void)
{
    static Region r;
    static uint8_t grid[H][W];
    FbRect whole = { 4, 4, 40, 30 }, hole = { 10, 12, 20, 18 };
    region_set(&r, whole);
    CHECK(region_subtract(&r, hole));
    CHECK(r.count == 4);
    paint(&r, grid);
    bool exact = true;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            exact &= grid[y][x] == (inside(whole, x, y) && !inside(hole, x, y));
    CHECK(exact);
    FbRect b = region_bounds(&r);
    CHECK(b.left == 4 && b.top == 4 && b.right == 40 && b.bottom == 30);

    CHECK(region_subtract(&r, (FbRect){ 50, 0, 60, 10 }));   // misses
    CHECK(r.count == 4);
    CHECK(region_subtract(&r, (FbRect){ 0, 0, W, H }));   // covers all
    CHECK(r.count == 0 && rect_empty(region_bounds(&r)));

    region_set(&r, (FbRect){ 5, 5, 5, 9 });   // an empty box: an empty region
    CHECK(r.count == 0);
}

// A grid of 1-pixel holes needs far more than GUI_REGION_BOXES boxes: the
// region keeps what it can, never covers a hole or anything outside, and
// its boxes never overlap.
static void test_overflow_never_gains_area(void)
{
    static Region r;
    static uint8_t grid[H][W];
    FbRect whole = { 0, 0, W, H };
    region_set(&r, whole);
    bool kept = true;
    for (int y = 1; y < H; y += 4)
        for (int x = 1; x < W; x += 4)
            kept &= region_subtract(&r, (FbRect){ (int16_t)x, (int16_t)y, (int16_t)(x + 1),
                                                  (int16_t)(y + 1) });
    CHECK(!kept);
    CHECK(r.count <= GUI_REGION_BOXES);
    paint(&r, grid);
    bool ok = true;
    int covered = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            bool hole = x % 4 == 1 && y % 4 == 1;
            ok &= grid[y][x] <= 1 && !(hole && grid[y][x]);
            covered += grid[y][x];
        }
    CHECK(ok);
    CHECK(covered > W * H / 2);   // lost some, not most
}

// Many cuts that leave few boxes in the end: merging keeps the area exact.
static void test_merging_is_exact(void)
{
    static Region r;
    static uint8_t grid[H][W];
    region_set(&r, (FbRect){ 0, 0, W, H });
    bool kept = true;
    for (int x = 0; x < W; x += 2)   // vertical stripes, every other column
        kept &= region_subtract(&r, (FbRect){ (int16_t)x, 0, (int16_t)(x + 1), H });
    CHECK(kept);
    CHECK(r.count == W / 2);
    paint(&r, grid);
    bool exact = true;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            exact &= grid[y][x] == (x % 2 == 1);
    CHECK(exact);
}

int main(void)
{
    test_rect_intersect();
    test_subtract();
    test_overflow_never_gains_area();
    test_merging_is_exact();
    return check_exit_code();
}
