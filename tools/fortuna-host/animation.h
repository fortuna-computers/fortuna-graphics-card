// The skeleton's animation: filled circles and rectangles bouncing around a
// black screen, built as SPI commands one frame at a time. Each frame moves
// every shape a fixed step, so shapes move faster when frames come faster.
//
// Two ways to draw a frame: animation_frame erases each shape at its old
// position and draws it again, on screen (flickers, tears); animation_frame_
// buffered clears the back buffer, draws every shape and swaps (needs a
// double-buffer mode; the card shows whole frames only).
#pragma once

#include <stddef.h>
#include <stdint.h>

enum { ANIMATION_SHAPES = 12 };

typedef struct {
    int16_t x, y;       // circle center, or rectangle top-left corner
    int16_t dx, dy;     // step per frame
    uint16_t size;      // circle radius, or rectangle width and height
    uint8_t color;
    bool circle;
} AnimShape;

typedef struct {
    AnimShape shapes[ANIMATION_SHAPES];
    bool drawn;         // false until the first frame: nothing to erase yet
} Animation;

void animation_init(Animation *a);

// Fills buf with the commands for the next frame (the first one also clears
// the screen) and advances the shapes; returns the byte count, or -1 if buf
// is too small (512 bytes is plenty).
int animation_frame(Animation *a, uint8_t *buf, size_t max);

// Clear, shapes, swap buffers (0x2C). Same return value.
int animation_frame_buffered(Animation *a, uint8_t *buf, size_t max);
