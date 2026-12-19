// Framebuffer: 4 bpp, two pixels per byte, first pixel in the high nibble,
// row by row (same layout as FVB format 0).
//
// The pixel format is fixed per binary (FORTUNA_BPP, set in CMake), so pixel
// access is inline with no function pointers. Coordinates are signed 16-bit;
// everything is clipped to the framebuffer bounds, so drawing partly or
// entirely off-screen is allowed. Colors are masked to the low 4 bits.
//
// Clip (GUI mode, gui/): drawing can be moved by an origin and clipped to a
// region, a list of disjoint rectangles (fb_set_clip). Only fb_set_pixel,
// fb_hline and fb_draw_packed write pixels, and they apply it; everything
// else draws in drawing coordinates and, to skip work, bounds its loops by
// the clip's view. Without a clip (fb_clip_none, the default after fb_init
// and fb_set_mode) drawing and screen coordinates are the same.
//
// The card's framebuffer is set up with fb_set_mode (one of the protocol's
// resolutions, single or double buffer); fb_init makes a single buffer of any
// size, for tests and tools.
//
// Double buffering: `pixels` is always the buffer being drawn, so the pixel
// functions and primitives never need to know which one it is. The output
// shows the other one (fb_shown). Core 0 asks for a swap (fb_request_swap,
// command 0x2C); the output flips at its next VSync (fb_vsync). Until then
// the dispatcher runs no more commands, since they would draw into the
// buffer about to be shown.
#pragma once

#include <stdatomic.h>
#include <stdint.h>

#if FORTUNA_BPP != 4
#error "Only FORTUNA_BPP=4 is supported"
#endif

// Largest framebuffer: fb_init and every mode fit in it.
enum { FB_MAX_WIDTH = 848, FB_MAX_HEIGHT = 480, FB_MAX_STRIDE = FB_MAX_WIDTH / 2 };

// Same numbers as the resolution bits of the protocol's mode switch (0x01).
typedef enum {
    FB_RES_640X480 = 0,
    FB_RES_640X240 = 1,
    FB_RES_320X240 = 2,
    FB_RES_848X480 = 3,   // 3-5: 16:9, only on a 16:9 monitor (output_aspect)
    FB_RES_848X240 = 4,
    FB_RES_424X240 = 5,
    FB_RES_COUNT,
    FB_RES_CUSTOM = -1,   // an fb_init size
} FbResolution;

// Mouse pointer (pointer.h). The output draws it on top of the shown buffer;
// it is never written into the pixels. x and y (the pointer's tip, always
// inside the framebuffer) are written and read only on Core 1 (input and
// output). It shows while a mouse is connected (set by the input, Core 1)
// unless the host hid it (command 0xF2, Core 0). Both flags start false, so
// a zeroed framebuffer shows the pointer as soon as a mouse is connected.
typedef struct {
    int16_t x;
    int16_t y;
    atomic_bool hidden;
    atomic_bool mouse;
} FbPointer;

// FPS overlay (fps.h): swaps per second, drawn by the output on top of the
// screen like the pointer. `on` is Core 0's (command 0x2D); the rest is
// written by the output's VSync (Core 1). It survives mode switches.
enum { FB_FPS_TEXT_HEIGHT = 14 };
typedef struct {
    atomic_bool on;
    uint16_t swaps;       // swaps carried out since the last update
    uint16_t vsyncs;      // VSyncs since the last update
    uint16_t value;       // swaps in the last second
    uint64_t text[FB_FPS_TEXT_HEIGHT];   // "NNN FPS" rendered, bit 63 = leftmost
} FbFps;

// Box overlay (box_overlay.h): a run-length encoded picture the output draws
// in the middle of the screen. Core 1 only; `on` guards the rest.
typedef struct {
    atomic_bool on;
    int16_t width;
    int16_t height;
    uint8_t *data;           // PackBits rows
    uint16_t *row_start;     // offset of each row in data
} FbBox;

// Rubber band (band.h): a rectangle's outline the output draws inverted.
// Core 0 writes it, the output reads it once per frame; seq (odd while
// written) keeps the four edges together.
typedef struct {
    atomic_uint seq;
    atomic_uint top_left;       // left in the high 16 bits, top in the low
    atomic_uint bottom_right;   // exclusive right and bottom, likewise
    atomic_bool on;
} FbBand;

// A rectangle with exclusive right and bottom edges.
typedef struct {
    int16_t left, top, right, bottom;
} FbRect;

// Drawing coordinates plus (dx, dy) are screen coordinates. view: the
// region's bounds in drawing coordinates (the whole framebuffer without a
// clip; empty when nothing may be drawn). boxes: the region on screen,
// disjoint; null when the view alone is the region (one rectangle).
typedef struct {
    int16_t dx, dy;
    FbRect view;
    const FbRect *boxes;
    int count;
} FbClip;

typedef struct Framebuffer {
    int16_t width;
    int16_t height;
    int stride;           // bytes per row
    uint8_t *pixels;      // the buffer being drawn
    uint8_t *buffers[2];  // buffers[1] is null with a single buffer
    int shown;            // index of the buffer on screen
    FbResolution resolution;
    atomic_bool swap_pending;
    FbPointer pointer;    // centred by fb_init / fb_set_mode; flags kept
    FbFps fps;            // kept by fb_init / fb_set_mode
    atomic_bool edge_frame;   // corner_dots.h; kept by fb_init / fb_set_mode
    FbBox box;                // box_overlay.h; kept by fb_init / fb_set_mode
    FbBand band;              // band.h; hidden by fb_init / fb_set_mode
    FbClip clip;              // reset by fb_init / fb_set_mode
#if FORTUNA_WORK_COUNTERS
    // Pixels written so far; the visual emulator turns it into the time the
    // Pico would take (comm_sdl.c). Compiled out of the Pico firmware.
    uint64_t pixels_drawn;
#endif
} Framebuffer;

// Allocates a cleared (color 0) single-buffer framebuffer of any size up to
// FB_MAX_WIDTH x FB_MAX_HEIGHT. Returns false on bad size or out of memory, leaving fb empty.
// fb must not hold buffers (fb_free first).
bool fb_init(Framebuffer *fb, int width, int height);

// Switches fb (empty or already set up) to a resolution, with one or two
// buffers, all cleared. The old buffers are freed first, since the new mode
// may need their memory. Returns false, after logging why, on a bad
// resolution or when the new buffers don't fit; fb then gets its old mode
// back (cleared), or is left empty if even that no longer fits.
bool fb_set_mode(Framebuffer *fb, FbResolution resolution, bool double_buffer);

void fb_free(Framebuffer *fb);

// Width and height of a resolution; false for an unknown one.
bool fb_resolution_size(FbResolution resolution, int *width, int *height);

static inline bool fb_is_double(const Framebuffer *fb)
{
    return fb->buffers[1] != nullptr;
}

// The pixels on screen (the same as `pixels` with a single buffer).
static inline const uint8_t *fb_shown(const Framebuffer *fb)
{
    return fb->buffers[fb->shown];
}

// Core 0 (command 0x2C): flip at the next VSync. With a single buffer
// nothing flips, but the request still holds the commands until the next
// VSync, so a host can wait for vertical blanking with it.
void fb_request_swap(Framebuffer *fb);

static inline bool fb_swap_pending(Framebuffer *fb)
{
    return atomic_load_explicit(&fb->swap_pending, memory_order_acquire);
}

// Called by the output at each VSync: carries out a requested swap (and
// counts it for the FPS overlay). The Pico's output calls it only for a swap
// it latched; every output calls fb_fps_vsync (fps.h) at every VSync.
void fb_vsync(Framebuffer *fb);

// Whether drawing coordinates (x, y) are inside the clip's view (without a
// clip: the framebuffer).
static inline bool fb_inside(const Framebuffer *fb, int x, int y)
{
    const FbRect *v = &fb->clip.view;
    return x >= v->left && y >= v->top && x < v->right && y < v->bottom;
}

// Clips drawing to the region boxes[0..count) (screen coordinates, disjoint;
// kept by pointer, so they must outlive the clip) with drawing coordinates
// moved by (dx, dy). count 0 lets nothing be drawn.
void fb_set_clip(Framebuffer *fb, int16_t dx, int16_t dy, const FbRect *boxes, int count);

// Back to the whole framebuffer, drawing coordinates = screen coordinates.
void fb_clip_none(Framebuffer *fb);

// Whether screen pixel (x, y) is in the clip's region (any box).
bool fb_clip_holds(const FbClip *clip, int x, int y);

// Writes a pixel at screen coordinates, with no clipping at all: for the
// framebuffer's own code, after it has clipped.
static inline void fb_write_pixel(Framebuffer *fb, int x, int y, uint8_t color)
{
    color &= 0x0F;
    uint8_t *byte = &fb->pixels[y * fb->stride + x / 2];
    if (x % 2 == 0)
        *byte = (uint8_t)((*byte & 0x0F) | (color << 4));
    else
        *byte = (uint8_t)((*byte & 0xF0) | color);
}

// Adds n written pixels to the work counter, when the build counts them.
static inline void fb_count_pixels(Framebuffer *fb, uint64_t n)
{
#if FORTUNA_WORK_COUNTERS
    fb->pixels_drawn += n;
#else
    (void)fb;
    (void)n;
#endif
}

static inline void fb_set_pixel(Framebuffer *fb, int16_t x, int16_t y, uint8_t color)
{
    if (!fb_inside(fb, x, y))
        return;
    int sx = x + fb->clip.dx, sy = y + fb->clip.dy;
    if (fb->clip.boxes != nullptr && !fb_clip_holds(&fb->clip, sx, sy))
        return;
    fb_count_pixels(fb, 1);
    fb_write_pixel(fb, sx, sy, color);
}

// Reads the screen: screen coordinates, whatever the clip. Pixels outside
// the framebuffer read as 0.
static inline uint8_t fb_get_pixel(const Framebuffer *fb, int16_t x, int16_t y)
{
    if (x < 0 || y < 0 || x >= fb->width || y >= fb->height)
        return 0;
    uint8_t byte = fb->pixels[y * fb->stride + x / 2];
    return x % 2 == 0 ? byte >> 4 : byte & 0x0F;
}

// Horizontal line from (x, y) rightwards, len pixels; len <= 0 draws nothing.
// Works on whole bytes; the base of fills, clear and filled shapes.
void fb_hline(Framebuffer *fb, int16_t x, int16_t y, int16_t len, uint8_t color);

// Drawing primitives (src/framebuffer/primitives.c). All clip to the
// framebuffer bounds and the clip. Filled shapes cover exactly their outline's pixels
// plus the interior, so an outline drawn over a fill lines up with it.

typedef struct {
    int16_t x;
    int16_t y;
} FbPoint;

// Filled polygons use a static scratch buffer of this many edge crossings.
enum { FB_MAX_POLYGON_POINTS = 256 };

// Fills the clip's region (without a clip: the whole framebuffer).
void fb_clear(Framebuffer *fb, uint8_t color);

// Both endpoints are drawn.
void fb_line(Framebuffer *fb, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color);

// Width or height 0 draws nothing. Sizes are unsigned, like the protocol's,
// so a rectangle can reach from INT16_MIN across the whole screen.
void fb_rect(Framebuffer *fb, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t color);
void fb_fill_rect(Framebuffer *fb, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t color);

// Dotted horizontal or vertical line: the pixels whose varying coordinate
// (x along a row, y along a column) is even, in drawing coordinates, so
// neighbouring lines line up. A single point counts as a row. Returns false
// and draws nothing for a slanted line.
bool fb_dotted_line(Framebuffer *fb, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color);

// Dotted outline (a focus ring): top and bottom rows at x, x + 2, ...; left
// and right columns at y + 2, y + 4, ... between those rows.
void fb_dotted_rect(Framebuffer *fb, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t color);

// Bevel: top row and left column in top_left, bottom row and right column in
// bottom_right (which also takes the top-right and bottom-left corners).
void fb_bevel_rect(Framebuffer *fb, int16_t x, int16_t y, uint16_t w, uint16_t h,
                   uint8_t top_left, uint8_t bottom_right);

// Radius 0 draws one pixel.
void fb_circle(Framebuffer *fb, int16_t cx, int16_t cy, uint16_t r, uint8_t color);
void fb_fill_circle(Framebuffer *fb, int16_t cx, int16_t cy, uint16_t r, uint8_t color);

// Open polyline through the points; one point draws a pixel, none draws nothing.
void fb_polyline(Framebuffer *fb, const FbPoint *points, int count, uint8_t color);

// Filled polygon, even-odd rule; the last point joins the first. Returns
// false and draws nothing when count > FB_MAX_POLYGON_POINTS.
bool fb_fill_polygon(Framebuffer *fb, const FbPoint *points, int count, uint8_t color);

// Scroll (src/framebuffer/scroll.c): moves the contents of the buffer being
// drawn, with command 0x2E's signs: positive dx moves them left, positive dy
// up (negative: right, down). The exposed area is filled with bg; offsets at
// or beyond the framebuffer size fill everything. It ignores the clip (GUI
// mode scrolls a window's part with fb_copy_rects instead, gui/windows.c).
// Vertical scrolling is one
// memory move; horizontal moves each row, and an odd dx also shifts every
// byte by half a byte, so it is the slowest.
void fb_scroll(Framebuffer *fb, int16_t dx, int16_t dy, uint8_t bg);

// Copy (src/framebuffer/scroll.c, GUI mode's window moves): copies the
// pixels of disjoint rectangles (screen coordinates) by (dx, dy), as if
// through a temporary buffer: sources and destinations may overlap. Rows and
// the pieces of a row are taken in an order that reads every pixel before
// anything overwrites it. Ignores the clip. Returns false, after logging,
// and copies nothing when there are more than FB_COPY_MAX_RECTS rectangles
// or one of them, or its destination, is not inside the framebuffer.
enum { FB_COPY_MAX_RECTS = 64 };
bool fb_copy_rects(Framebuffer *fb, const FbRect *boxes, int count, int16_t dx, int16_t dy);

// Packed pixels (src/framebuffer/blit.c): draws count pixels of src, packed
// two per byte like the framebuffer (first pixel in the high nibble),
// starting at src's pixel first_pixel, rightwards from (x, y). Pixels of
// color `transparent` are skipped; a value above 15 (FVB's 255) skips none,
// and then runs are copied a byte at a time (memcpy when source and
// destination share their nibble position, a half-byte shift of each byte
// when not). Clipped like everything.
void fb_draw_packed(Framebuffer *fb, int16_t x, int16_t y, const uint8_t *src, int first_pixel,
                    int count, uint8_t transparent);
