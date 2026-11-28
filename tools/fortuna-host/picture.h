// The skeleton's test picture as SPI commands: 16 color bars, a white
// border, a diagonal and a showcase of the drawing commands (0x20-0x27, 0x2E scroll)
// and of the image commands (0x10, 0x12, 0x29-0x2B) and text (0x11, 0x13,
// 0x28: built-in fonts and an uploaded one).
// Shared by the host skeleton (sends it to the card) and tests/test_skeleton
// (runs it through the test emulator and compares it with
// tests/reference/skeleton.png).
#pragma once

#include <stddef.h>
#include <stdint.h>

// The picture is drawn for a 640x480 screen.
enum { PICTURE_WIDTH = 640, PICTURE_HEIGHT = 480 };

// Fills buf with the picture's commands; returns the byte count, or -1 if
// buf is too small (4 KB is plenty).
int picture_build(uint8_t *buf, size_t max);
