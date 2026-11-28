// The skeleton's animation: filled circles and rectangles bouncing around a
// black screen, built as SPI commands one frame at a time. Each frame erases
// every shape at its old position, moves it a fixed step and draws it again,
// so shapes move faster when the link and the card are faster.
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
