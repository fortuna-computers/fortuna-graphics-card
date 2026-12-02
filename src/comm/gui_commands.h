// GUI mode's commands (0x90-0x98, protocol.md § GUI mode): parameter bytes
// in, window-table calls (gui/windows.h) out; exposures back out as Expose
// events. Run by the dispatcher through commands.c.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

// Enters GUI mode on fb (mode switch to mode 3): the root and its Expose.
void gui_commands_enter(Framebuffer *fb);

void cmd_create_window(Framebuffer *fb, const uint8_t *params);    // 0x90
void cmd_destroy_window(Framebuffer *fb, const uint8_t *params);   // 0x91
void cmd_configure_window(Framebuffer *fb, const uint8_t *params); // 0x92
void cmd_set_focus(Framebuffer *fb, const uint8_t *params);       // 0x93
void cmd_set_target(Framebuffer *fb, const uint8_t *params);       // 0x94
void cmd_set_insets(Framebuffer *fb, const uint8_t *params);       // 0x95
void cmd_motion_events(Framebuffer *fb, const uint8_t *params);    // 0x96 (graphics mode too)
