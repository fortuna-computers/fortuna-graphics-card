// The API reference: one client-library function per page (two short ones
// share a page), each with its C signature, what it does, its parameters,
// the SPI bytes of an example call shown field by field, and the picture
// the example draws. The index (api_index.c) lists them by section.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Drawing area of an example picture; examples use coordinates inside it.
enum { API_BOX_W = 288, API_BOX_H = 122 };

enum { API_MAX_FIELDS = 40, API_MAX_PARAMS = 8, API_MAX_EXPLAIN = 4 };

// A run of the example's bytes with one meaning, e.g. "x0" over 2 bytes.
typedef struct {
    const char *label;
    uint8_t len;
} ApiField;

typedef struct {
    char call[160];         // the example call, as C
    uint8_t bytes[160];     // what the client library built for it
    int len;                // bytes used, or -1
    ApiField fields[API_MAX_FIELDS];
    int field_count;
} ApiExample;

typedef struct {
    const char *name;
    const char *meaning;
} ApiParam;

typedef struct {
    const char *name;       // "fc_line"
    uint8_t opcode;         // commands only
    const char *command;    // the command's name in protocol.md, "Line"
    const char *signature;  // the C prototype; wrapped after commas
    const char *explain[API_MAX_EXPLAIN];   // a few short lines
    ApiParam params[API_MAX_PARAMS];        // after buf and max, which every builder has
    // Fills ex (call, bytes, fields) and, when `picture` is set, draws the
    // example with its marks in the box whose top-left corner is (ox, oy).
    void (*example)(ApiExample *ex, Framebuffer *fb, int ox, int oy);
    bool picture;
    // An event the card sends (or the parser), not a command: `command` is
    // shown instead of an opcode, `signature` holds the C struct the parser
    // fills, and the bytes come from the card.
    bool event;
    // A hardware page (api_hw_connector) has no signature: the index lists
    // it without an opcode, and it draws a page of its own.
} ApiFunc;

// Appends a field of len bytes to the example's byte layout.
void api_field(ApiExample *ex, const char *label, int len);

// Clears the screen and draws one function on the whole page, or two (b
// may be null) on half a page each, without pictures.
void api_draw_function_page(Framebuffer *fb, const char *section, const ApiFunc *a,
                            const ApiFunc *b);

// ---- Marks for the example pictures ----------------------------------------

// A label with its top-left corner at the example's (x, y), on a black box,
// kept inside the example's area.
void api_label(Framebuffer *fb, int ox, int oy, int x, int y, const char *text);

// Where a label goes: around a point, or for dimension lines, on the line
// or above it.
typedef enum { API_LABEL_ABOVE, API_LABEL_BELOW, API_LABEL_LEFT, API_LABEL_ON } ApiLabelPlace;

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
