#include "commands.h"

#include "bytes.h"
#include "dispatch.h"
#include "draw_commands.h"
#include "events.h"
#include "sysinfo/sysinfo.h"

// Mode byte of the info response, same format as the mode switch: until mode
// switching exists (task 6.4) the card always runs graphics, single buffer,
// 640x480.
enum { CURRENT_MODE = 1 << 4 | 0 };

static void cmd_info(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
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
static void cmd_noop(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    (void)params;
}

// Indexed by opcode; a null run means not implemented.
static const Command commands[256] = {
    [0x00] = { .name = "info", .run = cmd_info },
    [0x20] = { .name = "clear", .param_len = 1, .run = cmd_clear },
    [0x21] = { .name = "pixel", .param_len = 5, .run = cmd_pixel },
    [0x22] = { .name = "pixels", .param_len = 3, .run = cmd_pixels,
               .item_len = 4, .item = cmd_pixels_item },
    [0x23] = { .name = "pixels colored", .param_len = 2, .run = cmd_pixels_colored,
               .item_len = 5, .item = cmd_pixels_colored_item },
    [0x24] = { .name = "line", .param_len = 9, .run = cmd_line },
    [0x25] = { .name = "polyline", .param_len = 4, .run = cmd_polyline,
               .item_len = 4, .item = cmd_polyline_item, .end = cmd_polyline_end },
    [0x26] = { .name = "circle", .param_len = 8, .run = cmd_circle },
    [0x27] = { .name = "rect", .param_len = 10, .run = cmd_rect },
    [0xFF] = { .name = "no-op", .run = cmd_noop },
};

const Command *command_get(uint8_t opcode)
{
    const Command *cmd = &commands[opcode];
    return cmd->run != nullptr ? cmd : nullptr;
}
