// Screenshot read-back (0x03 start, 0x04 next, protocol.md § Screenshot):
// the shown framebuffer, or a rectangle of it, sent back as an FVB file in
// chunk events, one per "next". Read from the framebuffer row by row as the
// chunks go out: no copy of the screen, so later rows may show a newer
// picture if the screen changes meanwhile.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Data bytes in one chunk event (type, flags, length, then the data).
#define SCREENSHOT_CHUNK_DATA 240

void cmd_screenshot_start(Framebuffer *fb, const uint8_t *params);   // 0x03
void cmd_screenshot_next(Framebuffer *fb, const uint8_t *params);    // 0x04

// Drops a capture in progress (mode switch, demo, card reset).
void screenshot_reset(void);
