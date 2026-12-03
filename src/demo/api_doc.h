// The API reference: one client-library function (or event) per page, with
// its C signature, what it does, its parameters, the SPI bytes of an
// example call shown field by field, and the picture the example draws.
// The index (api_index.c) groups them into sections; a few pages (the
// connector, the guides) draw a page of their own.
#pragma once

#include "fortuna_client.h"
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
    char call[200];         // the example call, as C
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
    // A page of its own (the connector, the guides): no signature, opcode
    // or example; the index lists it by name and explain.
    void (*draw_page)(Framebuffer *fb);
} ApiFunc;

// The reference's sections in reading order (api_index.c), each with its
// entries in page order; the web site's generator (tools/site-api) reads
// them too.
enum { API_MAX_ENTRIES = 10 };

typedef struct {
    const ApiFunc *func;
    const char *summary;   // one line on the section's page
} ApiEntry;

typedef struct {
    const char *name;
    const char *blurb[2];  // two short lines on its tile
    const char *unit;      // what its entries are, for the tile: "functions"
    ApiEntry entries[API_MAX_ENTRIES];
} ApiSection;

int api_section_count(void);
// Section s and how many entries it has; nullptr (logged) out of range.
const ApiSection *api_section(int s, int *entries);

// Runs f's example: fills ex (call, bytes, fields) and, when f has a
// picture, draws it on its grid with the top-left corner at (ox, oy).
void api_run_example(Framebuffer *fb, const ApiFunc *f, ApiExample *ex, int ox, int oy);

// Colors of field k of an example's bytes (0 = the command or event type),
// for the bytes past the last field when k is -1: the box and its label.
void api_field_colors(int k, uint8_t *box, uint8_t *label);

// What every builder's buf and max mean (the note under a command's
// parameters).
extern const char api_buf_max_note[];

// Appends a field of len bytes to the example's byte layout.
void api_field(ApiExample *ex, const char *label, int len);

// Clears the screen and draws the function's page (its own, if it has one).
void api_draw_function_page(Framebuffer *fb, const char *section, const ApiFunc *f);

// ---- Event examples: bytes as the card sends them -----------------------------

void api_put8(ApiExample *ex, uint8_t v);
void api_put16(ApiExample *ex, uint16_t v);   // low byte first
void api_put32(ApiExample *ex, uint32_t v);
// The two bytes every event starts with: type, then flags.
void api_put_event_start(ApiExample *ex, uint8_t type, bool pressed, uint8_t modifiers);

// Feeds the example's bytes to the client library's parser; false if no
// event came out.
bool api_parse_event(const ApiExample *ex, FcEvent *out);

// Lines of text on the example's picture, one under the other.
void api_show_lines(Framebuffer *fb, int ox, int oy, const char *const *lines, int n);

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
