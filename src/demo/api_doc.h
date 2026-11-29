// Shared layout of the API reference pages: four panels per 640x480 page,
// each with a command's opcode and name, an example client-library call,
// the bytes it builds and the picture it draws, marked up like a technical
// drawing.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Drawing area of an example, in pixels; examples use coordinates inside it.
enum { API_BOX_W = 288, API_BOX_H = 122 };

typedef struct {
    char call[64];        // the C call, as text
    uint8_t bytes[128];   // what the client library built for it
    int len;              // bytes used, or -1
    uint8_t color;        // shown as a swatch after the call
} ApiExample;

typedef struct {
    uint8_t opcode;
    const char *name;
    const char *note;     // a few words on the right of the title
    // Fills ex and draws the example with its marks at (ox, oy), the
    // top-left corner of its box.
    void (*example)(ApiExample *ex, Framebuffer *fb, int ox, int oy);
} ApiEntry;

// Clears the page and draws its header and up to four entries.
void api_draw_page(Framebuffer *fb, const char *title, const ApiEntry *entries, int count);

// Where a label goes: around a point, or for dimension lines, on the line
// or above it.
typedef enum { API_LABEL_ABOVE, API_LABEL_BELOW, API_LABEL_LEFT, API_LABEL_ON } ApiLabelPlace;

// A label with its top-left corner at the example's (x, y), on a black box,
// kept inside the example's area.
void api_label(Framebuffer *fb, int ox, int oy, int x, int y, const char *text);

// Marks the example's point (x, y) and labels it "(x,y)".
void api_mark_point(Framebuffer *fb, int ox, int oy, int x, int y, ApiLabelPlace place);

// Marks the example's point (x, y) with a label of its own.
void api_mark_label(Framebuffer *fb, int ox, int oy, int x, int y, const char *label,
                    ApiLabelPlace place);

// Dimension lines: from (x, y), len pixels right (or down), with end ticks
// and "name=len" on the line (API_LABEL_ON) or above it. The vertical one
// puts its label to the right.
void api_dimension_h(Framebuffer *fb, int ox, int oy, int x, int y, int len, const char *name,
                     ApiLabelPlace place);
void api_dimension_v(Framebuffer *fb, int ox, int oy, int x, int y, int len, const char *name);
