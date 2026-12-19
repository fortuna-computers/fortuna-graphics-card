// The command table: what each opcode is called, how many bytes it takes and
// which handler runs it (protocol.md). dispatch.c is the machinery that reads
// the bytes; this table is the policy.
#pragma once

#include "framebuffer/framebuffer.h"
#include "output/output.h"

#include <stddef.h>
#include <stdint.h>

// A command is the opcode, then param_len fixed parameter bytes.
//
// A list command (item_len > 0) starts its parameters with a 16-bit item
// count, followed after the fixed part by that many items of item_len bytes
// each. Items are handed over one by one as they arrive, so a list larger
// than the receive queue still streams through.
//
// A stream command (stream_len set) is followed by stream_len(params) bytes
// of data (an uploaded file, raw pixels), handed over in chunks as they
// arrive. A command has items or a stream, not both.
typedef struct {
    const char *name;
    uint8_t param_len;
    void (*run)(Framebuffer *fb, const uint8_t *params);   // for a list or stream: its start
    uint8_t item_len;
    void (*item)(Framebuffer *fb, const uint8_t *item);
    uint32_t (*stream_len)(const uint8_t *params);
    void (*stream)(Framebuffer *fb, const uint8_t *data, size_t n);
    void (*end)(Framebuffer *fb);   // after the last item or byte; may be null
    // A resync cut the list or stream off: undo what run started (an upload
    // frees its slot). Null when there is nothing to undo; end is not called.
    void (*abort)(Framebuffer *fb);
    bool terminal;   // also runs in terminal mode; others are skipped there (bytes read, logged)
    bool draws;      // draws into the GUI target (0x20-0x2B, 0x2E, 0x2F-0x31)
} Command;

enum {
    COMMAND_MAX_PARAMS = 20,   // grows with the commands (0x90 create window)
    COMMAND_MAX_ITEM = 8,
};

// The command for an opcode, or null if it is not implemented.
const Command *command_get(uint8_t opcode);

// Whether a command may run in the card's current mode. When not (logged if
// it is a mistake), the dispatcher reads its bytes and drops them: anything
// but info, mode switch, aspect ratio, screenshot next, demo, echo and no-op
// in terminal mode; in GUI mode, drawing with no target, or (silently) into
// an empty or covered part.
bool command_allowed(uint8_t opcode, const Command *cmd);

// The framebuffer a command runs on: in GUI mode drawing goes to the
// target's (a double-buffered client area's back buffer); everything else
// gets the screen.
Framebuffer *command_fb(const Command *cmd, Framebuffer *screen);

// 0xF4 only marks the defragment as waiting; the dispatcher stops there, the
// platform raises busy (comm_busy) and the next comm_core_run does the work,
// so the host sees busy for as long as it takes.
bool commands_defragment_waiting(void);
void commands_run_defragment(void);   // does nothing unless one is waiting
void commands_reset(void);

// Graphics mode's setup menu (input/graphics_setup.h) closed with this
// aspect ratio, in graphics or GUI mode: switches the output to it and
// sends the host an "aspect ratio changed" event (12) when it changed. 4:3
// while a 16:9 resolution is shown first switches, in the same mode, to the
// 4:3 resolution with the same rows, as a mode switch (0x01) would: screen
// cleared, windows and slots emptied.
void commands_menu_aspect(Framebuffer *fb, OutputAspect aspect);
