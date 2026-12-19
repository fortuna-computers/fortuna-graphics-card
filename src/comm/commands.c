#include "commands.h"

#include "bytes.h"
#include "demo/demo.h"
#include "dispatch.h"
#include "draw_commands.h"
#include "events.h"
#include "font_commands.h"
#include "gui/windows.h"
#include "gui_commands.h"
#include "fonts/fonts.h"
#include "framebuffer/pointer.h"
#include "framebuffer/slot_memory.h"
#include "image_commands.h"
#include "images/images.h"
#include "input_events.h"
#include "screenshot.h"
#include "output/aspect.h"
#include "output/output.h"
#include "sysinfo/sysinfo.h"
#include "terminal_mode.h"

#include <stdatomic.h>
#include <stdio.h>

// Upper nibble of the mode byte (mode switch and info response).
enum { MODE_TERMINAL = 0, MODE_SINGLE = 1, MODE_DOUBLE = 2, MODE_GUI = 3 };

static const char *const resolution_names[FB_RES_COUNT] = {
    [FB_RES_640X480] = "640x480",
    [FB_RES_640X240] = "640x240",
    [FB_RES_320X240] = "320x240",
    [FB_RES_848X480] = "848x480",
    [FB_RES_848X240] = "848x240",
    [FB_RES_424X240] = "424x240",
};

// The mode byte for the info response: in terminal mode too, the resolution
// the screen has (the setup menu's). An fb_init framebuffer of another size
// (tests) reports 640x480.
static uint8_t current_mode(const Framebuffer *fb)
{
    uint8_t mode = terminal_mode_active() ? MODE_TERMINAL
                 : gui_active()           ? MODE_GUI
                 : fb_is_double(fb)       ? MODE_DOUBLE
                                          : MODE_SINGLE;
    uint8_t resolution = fb->resolution == FB_RES_CUSTOM ? FB_RES_640X480 : (uint8_t)fb->resolution;
    return (uint8_t)(mode << 4 | resolution);
}

static void cmd_info(Framebuffer *fb, const uint8_t *params)
{
    (void)params;
    SysInfo info;
    sysinfo_get(&info);

    uint8_t e[EVENT_INFO_SIZE];
    e[0] = EVENT_INFO;
    e[1] = event_flags(false, 0);
    e[2] = PROTOCOL_VERSION;
    e[3] = current_mode(fb);
    put_u32(&e[4], info.total_memory);
    put_u32(&e[8], info.available_memory);
    put_u32(&e[12], info.largest_free_block);
    e[16] = info.resolutions_single;
    e[17] = info.resolutions_double;
    e[18] = (uint8_t)((info.keyboard_connected ? 1 : 0)
                      | (info.mouse_connected ? 2 : 0)
                      | (info.output_type & 7) << 2
                      | 1 << 5);   // per-window double buffer (0x9B)
    put_u16(&e[19], info.max_spi_clock_khz);
    e[21] = FORTUNA_GUI_MAX_WINDOWS;
    event_push(e, sizeof e);
}

// 0x01. A rejected switch keeps the mode the card had (contents cleared if
// the framebuffer was already reallocated; a terminal starts over, GUI mode
// with a new root); the host sees it in the info response. A switch that
// gets as far as the output destroys every window and empties every image
// and uploaded font slot first (their memory may be needed). Terminal mode
// ignores the resolution bits (protocol.md); switching to it again restarts
// the terminal with a clear screen. While the demo runs (its built-in host
// switches modes) the slot memory stays with the demo.
static void cmd_mode_switch(Framebuffer *fb, const uint8_t *params)
{
    unsigned mode = params[0] >> 4;
    unsigned resolution = params[0] & 0x0F;
    fb_clip_none(fb);   // graphics mode's clip rectangle (0x9A) ends with the mode
    screenshot_reset();
    if (mode == MODE_TERMINAL) {
        gui_leave();
        terminal_mode_enter(fb);
        return;
    }
    if (mode != MODE_SINGLE && mode != MODE_DOUBLE && mode != MODE_GUI) {
        fprintf(stderr, "comm: mode switch rejected: reserved mode %u\n", mode);
        return;
    }
    if (resolution >= FB_RES_COUNT) {
        fprintf(stderr, "comm: mode switch rejected: reserved resolution %u\n", resolution);
        return;
    }
    if ((output_resolutions() & 1u << resolution) == 0) {
        fprintf(stderr, "comm: mode switch rejected: the output cannot show %s\n",
                resolution_names[resolution]);
        return;
    }
    bool double_buffer = mode == MODE_DOUBLE;
    bool was_terminal = terminal_mode_active();
    bool was_gui = gui_active();
    gui_leave();
    terminal_mode_leave();   // frees libvterm's memory for the new framebuffer
    images_delete_all();
    fonts_delete_all();
    slot_memory_release();   // the new framebuffer may need its memory
    if (output_set_mode((FbResolution)resolution, double_buffer)) {
        printf("comm: %s mode %s, %s buffer\n", mode == MODE_GUI ? "GUI" : "graphics",
               resolution_names[resolution], double_buffer ? "double" : "single");
        if (mode == MODE_GUI)
            gui_commands_enter(fb);
    } else if (was_terminal) {
        terminal_mode_enter(fb);   // claims what memory it can itself
        return;
    } else if (was_gui) {
        gui_commands_enter(fb);
    }
    if (!demo_running())
        slot_memory_claim();
}

// 0x02: the monitor's shape, until reboot (never saved). The output rejects
// 4:3 while a 16:9 resolution is shown (logged); nothing else changes.
static void cmd_aspect(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    if (params[0] > OUTPUT_ASPECT_16_9) {
        fprintf(stderr, "comm: aspect ratio rejected: reserved value %u\n", params[0]);
        return;
    }
    OutputAspect aspect = (OutputAspect)params[0];
    if (output_set_aspect(aspect))
        printf("comm: monitor aspect ratio %s\n", aspect == OUTPUT_ASPECT_16_9 ? "16:9" : "4:3");
}

void commands_menu_aspect(Framebuffer *fb, OutputAspect aspect)
{
    if (aspect == output_aspect())
        return;
    if (aspect == OUTPUT_ASPECT_4_3 && output_resolution_is_wide(fb->resolution)) {
        FbResolution narrow = output_narrow_resolution(fb->resolution);
        printf("comm: setup menu: 4:3 needs a 4:3 resolution, switching to %s\n",
               resolution_names[narrow]);
        uint8_t mode = (uint8_t)((current_mode(fb) & 0xF0) | narrow);
        cmd_mode_switch(fb, &mode);
    }
    if (!output_set_aspect(aspect))
        return;   // logged by the output
    printf("comm: setup menu: monitor aspect ratio %s\n", aspect == OUTPUT_ASPECT_16_9 ? "16:9" : "4:3");
    uint8_t e[EVENT_ASPECT_CHANGED_SIZE] = { EVENT_ASPECT_CHANGED, event_flags(false, 0), (uint8_t)aspect };
    event_push(e, sizeof e);
}

// 0xF4: compacts the slot memory of images and fonts. They keep their slot
// numbers; only their place in memory changes. Done on the next run, with
// busy up (commands.h). Atomic: the Pico's SPI interrupt reads it for the pin.
static atomic_bool defragment_waiting;

static void cmd_defragment(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    (void)params;
    atomic_store(&defragment_waiting, true);
}

bool commands_defragment_waiting(void)
{
    return atomic_load(&defragment_waiting);
}

void commands_run_defragment(void)
{
    if (!atomic_load(&defragment_waiting))
        return;
    slot_defragment();
    atomic_store(&defragment_waiting, false);
}

void commands_reset(void)
{
    atomic_store(&defragment_waiting, false);
}

// 0xF0: the demo takes over the card until reset; host bytes are ignored
// from here on (comm_core.c).
static void cmd_demo(Framebuffer *fb, const uint8_t *params)
{
    (void)params;
    gui_leave();
    fb_clip_none(fb);
    screenshot_reset();
    terminal_mode_leave();
    demo_start(fb);
    // From here on the demo's built-in host reads the events; the SPI side
    // sees idle (demo_running), so nothing is streaming out of the queue.
    events_reset();
}

// The host sends it while reading the event stream with nothing to say.
static void cmd_noop(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    (void)params;
}

// 0xF2: any nonzero byte shows the pointer (the default), zero hides it. It
// only appears while a mouse is connected.
static void cmd_pointer(Framebuffer *fb, const uint8_t *params)
{
    fb_pointer_show(fb, params[0] != 0);
}

// 0xF3: the byte comes back as an echo event, after every event queued
// before it, so the host can check the stream is in sync.
static void cmd_echo(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    uint8_t e[3] = { EVENT_ECHO, event_flags(false, 0), params[0] };
    event_push(e, sizeof e);
}

// Indexed by opcode; a null run means not implemented. An upload cut off by
// a resync is ended early, which fails it and frees its slot.
static const Command commands[256] = {
    [0x00] = { .name = "info", .run = cmd_info, .terminal = true },
    [0x01] = { .name = "mode switch", .param_len = 1, .run = cmd_mode_switch, .terminal = true },
    [0x02] = { .name = "aspect ratio", .param_len = 1, .run = cmd_aspect, .terminal = true },
    [0x03] = { .name = "screenshot start", .param_len = 8, .run = cmd_screenshot_start },
    // In terminal mode too: with no capture it answers an empty last chunk,
    // so a host waiting for a chunk is never left hanging.
    [0x04] = { .name = "screenshot next", .run = cmd_screenshot_next, .terminal = true },
    [0x10] = { .name = "upload image", .param_len = 6, .run = cmd_upload_image,
               .stream_len = cmd_upload_image_len, .stream = cmd_upload_image_data,
               .end = cmd_upload_image_end, .abort = cmd_upload_image_end },
    [0x11] = { .name = "upload font", .param_len = 6, .run = cmd_upload_font,
               .stream_len = cmd_upload_font_len, .stream = cmd_upload_font_data,
               .end = cmd_upload_font_end, .abort = cmd_upload_font_end },
    [0x12] = { .name = "delete image", .param_len = 2, .run = cmd_delete_image },
    [0x13] = { .name = "delete font", .param_len = 2, .run = cmd_delete_font },
    [0x20] = { .name = "clear", .param_len = 1, .run = cmd_clear, .draws = true },
    [0x21] = { .name = "pixel", .param_len = 5, .run = cmd_pixel, .draws = true },
    [0x22] = { .name = "pixels", .param_len = 3, .run = cmd_pixels,
               .item_len = 4, .item = cmd_pixels_item, .draws = true },
    [0x23] = { .name = "pixels colored", .param_len = 2, .run = cmd_pixels_colored,
               .item_len = 5, .item = cmd_pixels_colored_item, .draws = true },
    [0x24] = { .name = "line", .param_len = 9, .run = cmd_line, .draws = true },
    [0x25] = { .name = "polyline", .param_len = 4, .run = cmd_polyline,
               .item_len = 4, .item = cmd_polyline_item, .end = cmd_polyline_end,
               .draws = true },
    [0x26] = { .name = "circle", .param_len = 8, .run = cmd_circle, .draws = true },
    [0x27] = { .name = "rect", .param_len = 10, .run = cmd_rect, .draws = true },
    [0x28] = { .name = "text", .param_len = 10, .run = cmd_text,
               .stream_len = cmd_text_len, .stream = cmd_text_data, .end = cmd_text_end,
               .draws = true },
    [0x29] = { .name = "image", .param_len = 6, .run = cmd_image, .draws = true },
    [0x2A] = { .name = "advanced image", .param_len = 7, .run = cmd_image_advanced,
               .stream_len = cmd_image_advanced_len, .stream = cmd_image_advanced_data,
               .end = cmd_image_advanced_end, .draws = true },
    [0x2B] = { .name = "raw pixels", .param_len = 8, .run = cmd_raw_pixels,
               .stream_len = cmd_raw_pixels_len, .stream = cmd_raw_pixels_data, .draws = true },
    [0x2C] = { .name = "swap buffers", .run = cmd_swap },
    [0x2D] = { .name = "show FPS", .param_len = 1, .run = cmd_show_fps },
    [0x2E] = { .name = "scroll", .param_len = 5, .run = cmd_scroll, .draws = true },
    [0x2F] = { .name = "dotted line", .param_len = 9, .run = cmd_dotted_line, .draws = true },
    [0x30] = { .name = "dotted rect", .param_len = 9, .run = cmd_dotted_rect, .draws = true },
    [0x31] = { .name = "bevel rect", .param_len = 10, .run = cmd_bevel_rect, .draws = true },
    [0x90] = { .name = "create window", .param_len = 20, .run = cmd_create_window },
    [0x91] = { .name = "destroy window", .param_len = 2, .run = cmd_destroy_window },
    [0x92] = { .name = "configure window", .param_len = 10, .run = cmd_configure_window },
    [0x93] = { .name = "set focus", .param_len = 2, .run = cmd_set_focus },
    [0x94] = { .name = "set target", .param_len = 3, .run = cmd_set_target },
    [0x95] = { .name = "set insets", .param_len = 10, .run = cmd_set_insets },
    [0x96] = { .name = "motion events", .param_len = 3, .run = cmd_motion_events },
    [0x97] = { .name = "define zone set", .param_len = 2, .run = cmd_define_zone_set,
               .stream_len = cmd_define_zone_set_len, .stream = cmd_define_zone_set_data,
               .end = cmd_define_zone_set_end },
    [0x98] = { .name = "window zone set", .param_len = 3, .run = cmd_window_zone_set },
    [0x99] = { .name = "set background", .param_len = 3, .run = cmd_set_background },
    [0x9A] = { .name = "set clip", .param_len = 8, .run = cmd_set_clip },
    [0x9B] = { .name = "double buffer", .param_len = 3, .run = cmd_double_buffer },
    [0x9C] = { .name = "swap window", .param_len = 2, .run = cmd_swap_window },
    [0x9D] = { .name = "frame events", .param_len = 3, .run = cmd_frame_events },
    [0xF0] = { .name = "demo", .run = cmd_demo, .terminal = true },
    [0xF2] = { .name = "mouse pointer", .param_len = 1, .run = cmd_pointer },
    [0xF3] = { .name = "echo", .param_len = 1, .run = cmd_echo, .terminal = true },
    [0xF4] = { .name = "defragment", .run = cmd_defragment },
    [0xFF] = { .name = "no-op", .run = cmd_noop, .terminal = true },
};

bool command_allowed(uint8_t opcode, const Command *cmd)
{
    if (!cmd->terminal && terminal_mode_active()) {
        fprintf(stderr, "comm: 0x%02X %s ignored in terminal mode (switch to graphics first)\n",
                opcode, cmd->name);
        return false;
    }
    if (cmd->draws && gui_active()) {
        if (!gui_has_target()) {
            fprintf(stderr, "comm: 0x%02X %s dropped: no target (set one with 0x94)\n", opcode,
                    cmd->name);
            return false;
        }
        if (!gui_target_visible())
            return false;   // an empty or covered part: nothing to draw, nothing wrong
    }
    return true;
}

Framebuffer *command_fb(const Command *cmd, Framebuffer *screen)
{
    return cmd->draws && gui_active() ? gui_target_fb() : screen;
}

const Command *command_get(uint8_t opcode)
{
    const Command *cmd = &commands[opcode];
    return cmd->run != nullptr ? cmd : nullptr;
}
