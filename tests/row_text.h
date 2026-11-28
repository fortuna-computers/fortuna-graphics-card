// Framebuffer rows as text, for exact pixel checks in tests.
#pragma once

#include "check.h"
#include "framebuffer/framebuffer.h"

#include <string.h>

// Row y as hex digits, one per pixel, e.g. "05aa0".
static inline const char *row_text(const Framebuffer *fb, int y)
{
    static char text[641];
    for (int x = 0; x < fb->width; x++)
        text[x] = "0123456789abcdef"[fb_get_pixel(fb, (int16_t)x, (int16_t)y)];
    text[fb->width] = '\0';
    return text;
}

#define CHECK_ROW(fb, y, expected) CHECK(strcmp(row_text((fb), (y)), (expected)) == 0)
