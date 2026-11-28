// The command table: what each opcode is called, how many bytes it takes and
// which handler runs it (protocol.md). dispatch.c is the machinery that reads
// the bytes; this table is the policy.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// A command is the opcode, then param_len fixed parameter bytes.
//
// A list command (item_len > 0) starts its parameters with a 16-bit item
// count, followed after the fixed part by that many items of item_len bytes
// each. Items are handed over one by one as they arrive, so a list larger
// than the receive queue still streams through.
typedef struct {
    const char *name;
    uint8_t param_len;
    void (*run)(Framebuffer *fb, const uint8_t *params);   // for a list: its start
    uint8_t item_len;
    void (*item)(Framebuffer *fb, const uint8_t *item);
    void (*end)(Framebuffer *fb);   // after the last item; may be null
} Command;

enum {
    COMMAND_MAX_PARAMS = 16,   // grows with the commands
    COMMAND_MAX_ITEM = 8,
};

// The command for an opcode, or null if it is not implemented.
const Command *command_get(uint8_t opcode);
