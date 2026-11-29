// The dead-key table: two-key sequences of the XKB Compose file (en_US.UTF-8)
// that start with a dead key, kept only for the marks and base characters
// the built-in layouts can type, with a few overrides (compose.c).
#pragma once

#include "input/layout.h"

#include <xkbcommon/xkbcommon.h>

typedef struct {
    LayoutCompose *entries;   // sorted by mark, then base
    size_t count;
} ComposeTable;

// Builds the table for these layouts. Returns false, after logging why, when
// the Compose file can't be read.
bool compose_read(struct xkb_context *ctx, const KeyLayout *layouts, size_t n, ComposeTable *out);
