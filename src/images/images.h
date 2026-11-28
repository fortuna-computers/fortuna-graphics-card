// Images module: the image slot table, FVB upload and image drawing
// (doc/modules/images.md, protocol.md § Upload and § Framebuffer drawing).
//
// Slots 0..IMAGE_SLOTS-1 hold one image each, stored uncompressed (FVB
// format 0 layout) in slot memory, whatever format it was uploaded in. An
// upload into an occupied slot is rejected: the host deletes it first.
// Uploads stream: the communication module hands over the file's bytes as
// they arrive, so a file larger than the receive queue goes through. Every
// failure is logged and leaves the slot empty; drawing an empty slot draws
// nothing.
#pragma once

#include "framebuffer/framebuffer.h"

#include <stddef.h>
#include <stdint.h>

enum { IMAGE_SLOTS = 1024 };

// Upload (0x10): begin, then every byte of the FVB file (in any chunks),
// then end once all `size` bytes were handed over. A new begin abandons an
// upload that never ended.
void images_upload_begin(uint16_t slot, uint32_t size);
void images_upload_data(const uint8_t *data, size_t n);
void images_upload_end(void);

// Delete (0x12): frees the slot's memory; an empty slot is left alone.
void images_delete(uint16_t slot);

// Empties every slot (and abandons an upload): the mode switch does it.
void images_delete_all(void);

// Draws the whole image with its top-left corner at (x, y), skipping its
// transparent color (0x29).
void images_draw(Framebuffer *fb, int16_t x, int16_t y, uint16_t slot);

// Advanced image (0x2A). The region (when `region` is set) is cut first,
// clipped to the image, then flipped, then rotated clockwise by
// rotation * 90 degrees; (x, y) is the top-left corner of the result.
typedef struct {
    bool flip_h;
    bool flip_v;
    uint8_t rotation;   // 0..3
    bool region;
    uint16_t rx, ry, rw, rh;
} ImageOptions;

void images_draw_ex(Framebuffer *fb, int16_t x, int16_t y, uint16_t slot, const ImageOptions *opt);
