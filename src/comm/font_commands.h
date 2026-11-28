// Handlers of the font and text commands (protocol.md § Upload, 0x28, 0x2D):
// they unpack the parameters and call the fonts module (and the
// framebuffer's FPS overlay).
#pragma once

#include "framebuffer/framebuffer.h"

#include <stddef.h>
#include <stdint.h>

// 0x11 upload font: a stream of the FVF file's bytes.
void cmd_upload_font(Framebuffer *fb, const uint8_t *params);
uint32_t cmd_upload_font_len(const uint8_t *params);
void cmd_upload_font_data(Framebuffer *fb, const uint8_t *data, size_t n);
void cmd_upload_font_end(Framebuffer *fb);

// 0x13 delete font slot.
void cmd_delete_font(Framebuffer *fb, const uint8_t *params);

// 0x28 text: the UTF-8 bytes stream in and are drawn as they are decoded.
void cmd_text(Framebuffer *fb, const uint8_t *params);
uint32_t cmd_text_len(const uint8_t *params);
void cmd_text_data(Framebuffer *fb, const uint8_t *data, size_t n);
void cmd_text_end(Framebuffer *fb);

// 0x2D show FPS.
void cmd_show_fps(Framebuffer *fb, const uint8_t *params);
