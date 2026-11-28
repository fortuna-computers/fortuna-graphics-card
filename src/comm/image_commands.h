// Handlers of the upload and image commands (protocol.md § Upload, 0x29,
// 0x2A, 0x2B): they unpack the parameters and call the images module.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stddef.h>
#include <stdint.h>

// 0x10 upload image: a stream of the FVB file's bytes.
void cmd_upload_image(Framebuffer *fb, const uint8_t *params);
uint32_t cmd_upload_image_len(const uint8_t *params);
void cmd_upload_image_data(Framebuffer *fb, const uint8_t *data, size_t n);
void cmd_upload_image_end(Framebuffer *fb);

// 0x12 delete image slot.
void cmd_delete_image(Framebuffer *fb, const uint8_t *params);

// 0x29 image.
void cmd_image(Framebuffer *fb, const uint8_t *params);

// 0x2A advanced image: the optional sub-region arrives as an 8-byte stream.
void cmd_image_advanced(Framebuffer *fb, const uint8_t *params);
uint32_t cmd_image_advanced_len(const uint8_t *params);
void cmd_image_advanced_data(Framebuffer *fb, const uint8_t *data, size_t n);
void cmd_image_advanced_end(Framebuffer *fb);

// 0x2B raw pixels: rows of packed pixels, drawn as they arrive.
void cmd_raw_pixels(Framebuffer *fb, const uint8_t *params);
uint32_t cmd_raw_pixels_len(const uint8_t *params);
void cmd_raw_pixels_data(Framebuffer *fb, const uint8_t *data, size_t n);
