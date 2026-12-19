// GUI mode's commands (0x90-0x9D, protocol.md § GUI mode): parameter bytes
// in, window-table calls (gui/windows.h) out; exposures back out as Expose
// events. Run by the dispatcher through commands.c.
#pragma once

#include "framebuffer/framebuffer.h"
#include "gui/windows.h"

#include <stddef.h>
#include <stdint.h>

// Enters GUI mode on fb (mode switch to mode 3): the root and its Expose.
void gui_commands_enter(Framebuffer *fb);

// "Configured" (type 6) for the geometry the card chose: placement and
// default size (through the window table's reports), the end of a drag
// (drag.c).
void gui_commands_send_configured(uint16_t window, GuiRect rect);

void cmd_create_window(Framebuffer *fb, const uint8_t *params);    // 0x90
void cmd_destroy_window(Framebuffer *fb, const uint8_t *params);   // 0x91
void cmd_configure_window(Framebuffer *fb, const uint8_t *params); // 0x92
void cmd_set_focus(Framebuffer *fb, const uint8_t *params);       // 0x93
void cmd_set_target(Framebuffer *fb, const uint8_t *params);       // 0x94
void cmd_set_insets(Framebuffer *fb, const uint8_t *params);       // 0x95
void cmd_motion_events(Framebuffer *fb, const uint8_t *params);    // 0x96 (graphics mode too)

// 0x97, a stream command: set, count, then count zones of 9 bytes.
void cmd_define_zone_set(Framebuffer *fb, const uint8_t *params);
uint32_t cmd_define_zone_set_len(const uint8_t *params);
void cmd_define_zone_set_data(Framebuffer *fb, const uint8_t *data, size_t n);
void cmd_define_zone_set_end(Framebuffer *fb);

void cmd_window_zone_set(Framebuffer *fb, const uint8_t *params);  // 0x98
void cmd_set_background(Framebuffer *fb, const uint8_t *params);   // 0x99
void cmd_set_clip(Framebuffer *fb, const uint8_t *params);         // 0x9A (graphics mode too)
void cmd_double_buffer(Framebuffer *fb, const uint8_t *params);    // 0x9B
void cmd_swap_window(Framebuffer *fb, const uint8_t *params);      // 0x9C
void cmd_frame_events(Framebuffer *fb, const uint8_t *params);     // 0x9D (graphics mode too)
