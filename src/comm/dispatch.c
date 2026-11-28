#include "dispatch.h"

#include "events.h"
#include "rx_queue.h"
#include "sysinfo/sysinfo.h"

#include <stdint.h>
#include <stdio.h>

enum { MAX_PARAMS = 16 };   // grows with the commands; fixed-size ones only for now

typedef struct {
    const char *name;
    uint8_t param_len;
    void (*run)(const uint8_t *params);
} Command;

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

// Mode byte of the info response, same format as the mode switch: until mode
// switching exists (task 6.4) the card always runs graphics, single buffer,
// 640x480.
enum { CURRENT_MODE = 1 << 4 | 0 };

static void cmd_info(const uint8_t *params)
{
    (void)params;
    SysInfo info;
    sysinfo_get(&info);

    uint8_t e[EVENT_MAX_SIZE];
    e[0] = event_header(EVENT_INFO, false, 0);
    e[1] = PROTOCOL_VERSION;
    e[2] = CURRENT_MODE;
    put_u32(&e[3], info.total_memory);
    put_u32(&e[7], info.available_memory);
    put_u32(&e[11], info.largest_free_block);
    e[15] = info.resolutions_single;
    e[16] = info.resolutions_double;
    e[17] = (uint8_t)((info.keyboard_connected ? 1 : 0)
                      | (info.mouse_connected ? 2 : 0)
                      | (info.output_type & 7) << 2);
    e[18] = info.max_spi_clock_mhz;
    event_push(e, sizeof e);
}

// The host sends it while reading the event stream with nothing to say.
static void cmd_noop(const uint8_t *params)
{
    (void)params;
}

// Indexed by opcode; a null run means not implemented.
static const Command commands[256] = {
    [0x00] = { "info", 0, cmd_info },
    [0xFF] = { "no-op", 0, cmd_noop },
};

static bool trace;

void dispatch_set_trace(bool on)
{
    trace = on;
}

static void print_command(uint8_t opcode, const Command *cmd, const uint8_t *params)
{
    printf("comm: 0x%02X %s", opcode, cmd->name);
    for (size_t i = 0; i < cmd->param_len; i++)
        printf(" %02X", params[i]);
    printf("\n");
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

void dispatch_run(void)
{
    size_t skipped = 0;
    uint8_t first_skipped = 0;
    while (rxq_count() > 0) {
        uint8_t opcode = rxq_peek(0);
        const Command *cmd = &commands[opcode];
        if (cmd->run == nullptr) {
            if (skipped++ == 0)
                first_skipped = opcode;
            rxq_drop(1);
            continue;
        }
        if (cmd->param_len > MAX_PARAMS) {   // table bug: MAX_PARAMS must grow
            fprintf(stderr, "comm: opcode 0x%02X (%s) has %u params, max is %d; byte skipped\n",
                    opcode, cmd->name, cmd->param_len, MAX_PARAMS);
            rxq_drop(1);
            continue;
        }
        if (rxq_count() < 1u + cmd->param_len)
            break;   // wait for the rest of the command

        report_skipped(skipped, first_skipped);
        skipped = 0;
        uint8_t params[MAX_PARAMS];
        for (size_t i = 0; i < cmd->param_len; i++)
            params[i] = rxq_peek(1 + i);
        rxq_drop(1u + cmd->param_len);
        if (trace && cmd->run != cmd_noop)
            print_command(opcode, cmd, params);
        cmd->run(params);
    }
    report_skipped(skipped, first_skipped);
}
