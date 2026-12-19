// Framebuffer drawing commands (0x20-0x27, 0x2C swap, 0x2E scroll, 0x2F-0x31 dotted and bevel, protocol.md): parameter bytes in,
// framebuffer primitives out. Run by the dispatcher through commands.c.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stdint.h>

void cmd_clear(Framebuffer *fb, const uint8_t *params);
void cmd_pixel(Framebuffer *fb, const uint8_t *params);
void cmd_pixels(Framebuffer *fb, const uint8_t *params);
void cmd_pixels_item(Framebuffer *fb, const uint8_t *item);
void cmd_pixels_colored(Framebuffer *fb, const uint8_t *params);
void cmd_pixels_colored_item(Framebuffer *fb, const uint8_t *item);
void cmd_line(Framebuffer *fb, const uint8_t *params);
void cmd_polyline(Framebuffer *fb, const uint8_t *params);
void cmd_polyline_item(Framebuffer *fb, const uint8_t *item);
void cmd_polyline_end(Framebuffer *fb);
void cmd_circle(Framebuffer *fb, const uint8_t *params);
void cmd_rect(Framebuffer *fb, const uint8_t *params);
void cmd_dotted_line(Framebuffer *fb, const uint8_t *params);
void cmd_dotted_rect(Framebuffer *fb, const uint8_t *params);
void cmd_bevel_rect(Framebuffer *fb, const uint8_t *params);
void cmd_swap(Framebuffer *fb, const uint8_t *params);
void cmd_scroll(Framebuffer *fb, const uint8_t *params);
