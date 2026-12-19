#include "dispatch.h"

#include "bytes.h"
#include "commands.h"
#include "demo/demo.h"
#include "frames.h"
#include "rx_queue.h"
#include "terminal_mode.h"

#include <stdint.h>
#include <stdio.h>

static Framebuffer *target;
static Framebuffer *drawn;   // what the current command draws into (command_fb)
static bool trace;

// Where the command bytes come from: the SPI receive queue, or a buffer
// handed over by dispatch_run_local.
typedef struct {
    size_t (*count)(void);
    uint8_t (*peek)(size_t offset);
    void (*drop)(size_t n);
} ByteSource;

static const ByteSource spi_source = { rxq_count, rxq_peek, rxq_drop };

static struct {
    const uint8_t *bytes;
    size_t len;
    size_t pos;
} local;

static size_t local_count(void)
{
    return local.len - local.pos;
}

static uint8_t local_peek(size_t offset)
{
    return local.bytes[local.pos + offset];
}

static void local_drop(size_t n)
{
    local.pos += n;
}

static const ByteSource local_source = { local_count, local_peek, local_drop };

static const ByteSource *src = &spi_source;

// The list or stream command whose items or bytes are still arriving (null
// when none).
static const Command *list;
static uint16_t items_left;
static const Command *stream;
static uint32_t stream_left;
// The current list or stream belongs to a command skipped in terminal mode:
// its bytes are read and thrown away.
static bool skipping;

void dispatch_reset(Framebuffer *fb)
{
    target = fb;
    drawn = fb;
    list = nullptr;
    items_left = 0;
    stream = nullptr;
    stream_left = 0;
    skipping = false;
}

void dispatch_set_trace(bool on)
{
    trace = on;
}

static void print_command(uint8_t opcode, const Command *cmd, const uint8_t *params)
{
    printf("comm: 0x%02X %s", opcode, cmd->name);
    for (size_t i = 0; i < cmd->param_len; i++)
        printf(" %02X", params[i]);
    if (cmd->item_len > 0)
        printf(" (%u items)", get_u16(params));
    if (cmd->stream_len != nullptr)
        printf(" (%lu bytes follow)", (unsigned long)cmd->stream_len(params));
    printf("\n");
}

void dispatch_resync(void)
{
    size_t dropped;
    if (!rxq_take_resync(&dropped))
        return;
    const Command *cut = list != nullptr ? list : stream;
    if (cut != nullptr && cut->abort != nullptr && !skipping)
        cut->abort(drawn);
    fprintf(stderr, "comm: resync: %zu unrun byte%s dropped%s%s\n", dropped,
            dropped == 1 ? "" : "s", cut != nullptr ? ", cut off: " : "",
            cut != nullptr ? cut->name : "");
    list = nullptr;
    items_left = 0;
    stream = nullptr;
    stream_left = 0;
    skipping = false;
}

// The SDL emulator's timing model counts the pixels written into the screen
// framebuffer; a back buffer's (GUI mode) are added there.
static void count_work(void)
{
#if FORTUNA_WORK_COUNTERS
    if (drawn != target) {
        target->pixels_drawn += drawn->pixels_drawn;
        drawn->pixels_drawn = 0;
    }
#endif
}

// Unknown bytes come in bursts (wrong SPI mode, lost sync), so a run of them
// is logged once, not byte by byte: printing every byte would slow Core 0
// down and push the queue towards busy.
static void report_skipped(size_t count, uint8_t first)
{
    if (count > 0)
        fprintf(stderr, "comm: skipped %zu unknown byte%s, first 0x%02X\n", count,
                count == 1 ? "" : "s", first);
}

static void read_bytes(uint8_t *dst, size_t n)
{
    for (size_t i = 0; i < n; i++)
        dst[i] = src->peek(i);
    src->drop(n);
}

// Runs the items of the current list that have arrived; returns false while
// the list still waits for more bytes.
static bool run_list_items(void)
{
    while (items_left > 0) {
        if (src->count() < list->item_len)
            return false;
        uint8_t item[COMMAND_MAX_ITEM];
        read_bytes(item, list->item_len);
        if (!skipping)
            list->item(drawn, item);
        items_left--;
    }
    if (list->end != nullptr && !skipping)
        list->end(drawn);
    count_work();
    list = nullptr;
    return true;
}

// Hands over the stream bytes that have arrived; returns false while the
// stream still waits for more.
static bool run_stream(void)
{
    while (stream_left > 0) {
        size_t n = src->count();
        if (n == 0)
            return false;
        uint8_t chunk[64];
        if (n > sizeof chunk)
            n = sizeof chunk;
        if (n > stream_left)
            n = stream_left;
        read_bytes(chunk, n);
        if (!skipping)
            stream->stream(drawn, chunk, n);
        stream_left -= (uint32_t)n;
    }
    if (stream->end != nullptr && !skipping)
        stream->end(drawn);
    count_work();
    stream = nullptr;
    return true;
}

// A table entry larger than the buffers here is a bug in commands.c.
static bool fits(uint8_t opcode, const Command *cmd)
{
    if (cmd->param_len <= COMMAND_MAX_PARAMS && cmd->item_len <= COMMAND_MAX_ITEM)
        return true;
    fprintf(stderr, "comm: opcode 0x%02X (%s) too large for the dispatcher (%u params, %u per item)\n",
            opcode, cmd->name, cmd->param_len, cmd->item_len);
    return false;
}

// Runs one command whose opcode is next in the source, if all its fixed
// bytes are there; returns false when it must wait for more. An unknown
// opcode's byte is dropped and counted in *skipped.
static bool run_command(size_t *skipped, uint8_t *first_skipped)
{
    uint8_t opcode = src->peek(0);
    const Command *cmd = command_get(opcode);
    if (cmd == nullptr || !fits(opcode, cmd)) {
        if ((*skipped)++ == 0)
            *first_skipped = opcode;
        src->drop(1);
        return true;
    }
    if (src->count() < 1u + cmd->param_len)
        return false;   // wait for the rest of the command

    report_skipped(*skipped, *first_skipped);
    *skipped = 0;
    uint8_t params[COMMAND_MAX_PARAMS];
    src->drop(1);
    read_bytes(params, cmd->param_len);
    if (trace && opcode != 0xFF)
        print_command(opcode, cmd, params);
    skipping = !command_allowed(opcode, cmd);
    drawn = skipping ? target : command_fb(cmd, target);
    if (!skipping)
        cmd->run(drawn, params);
    count_work();
    if (cmd->item_len > 0) {
        list = cmd;
        items_left = get_u16(params);
    } else if (cmd->stream_len != nullptr) {
        stream = cmd;
        stream_left = cmd->stream_len(params);
    }
    return true;
}

void dispatch_run(void)
{
    if (target == nullptr) {
        fprintf(stderr, "comm: dispatcher has no framebuffer (dispatch_reset not called)\n");
        return;
    }
    size_t skipped = 0;
    uint8_t first_skipped = 0;
    for (;;) {
        dispatch_resync();
        if (list != nullptr && !run_list_items())
            break;
        if (stream != nullptr && !run_stream())
            break;
        // After a swap request, commands would draw into the buffer about to
        // be shown: they wait for the VSync.
        if (fb_swap_pending(target))
            break;
        frames_vsync_passed();   // a window's flip, "frame shown"
        // After 0xF0 the rest belongs to the demo (comm_core_run drops it).
        if (demo_running())
            break;
        // After 0xF4 the platform raises busy before the defragment runs.
        if (commands_defragment_waiting())
            break;
        if (rxq_count() == 0 || !run_command(&skipped, &first_skipped))
            break;
    }
    report_skipped(skipped, first_skipped);
}

// A local list or stream left unfinished: its end never comes.
static void drop_unfinished(void)
{
    const Command *cut = list != nullptr ? list : stream;
    if (cut == nullptr)
        return;
    if (cut->abort != nullptr && !skipping)
        cut->abort(drawn);
    fprintf(stderr, "comm: local command cut off: %s\n", cut->name);
    list = nullptr;
    items_left = 0;
    stream = nullptr;
    stream_left = 0;
    skipping = false;
}

bool dispatch_mid_command(void)
{
    return list != nullptr || stream != nullptr;
}

void dispatch_run_local(const uint8_t *bytes, size_t n)
{
    if (target == nullptr) {
        fprintf(stderr, "comm: dispatcher has no framebuffer (dispatch_reset not called)\n");
        return;
    }
    if (list != nullptr || stream != nullptr) {
        fprintf(stderr, "comm: %zu local bytes dropped: host command %s still arriving\n", n,
                (list != nullptr ? list : stream)->name);
        return;
    }
    local.bytes = bytes;
    local.len = n;
    local.pos = 0;
    src = &local_source;
    size_t skipped = 0;
    uint8_t first_skipped = 0;
    for (;;) {
        if (list != nullptr && !run_list_items())
            break;
        if (stream != nullptr && !run_stream())
            break;
        if (fb_swap_pending(target))
            break;   // the bytes after a swap can't wait for the VSync here
        if (local_count() == 0 || !run_command(&skipped, &first_skipped))
            break;
    }
    report_skipped(skipped, first_skipped);
    drop_unfinished();
    if (local_count() > 0)
        fprintf(stderr, "comm: %zu local bytes dropped (a command cut off, or after a swap)\n",
                local_count());
    src = &spi_source;
    local.bytes = nullptr;
    local.len = local.pos = 0;
}
