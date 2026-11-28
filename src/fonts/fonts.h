// Fonts module: the font slot table and FVF upload (doc/modules/fonts.md,
// protocol.md § Upload).
//
// Slots 0..FONT_BUILTIN_SLOTS-1 hold the built-in fonts (const, in flash;
// empty ones stay empty); they can't be uploaded into or deleted. Slots
// FONT_BUILTIN_SLOTS..FONT_SLOTS-1 take fonts uploaded by the host, sliced
// into the in-memory format (font.h) while the file streams in, so a file
// larger than the receive queue goes through. As with images, an upload into
// an occupied slot is rejected (delete it first), and every failure is
// logged and leaves the slot empty.
#pragma once

#include "font.h"

#include <stddef.h>
#include <stdint.h>

enum { FONT_SLOTS = 16, FONT_BUILTIN_SLOTS = 8 };

// The font in a slot, or null for an empty or out-of-range slot. Valid
// until the slot is deleted or slot memory is defragmented (0xF4).
const Font *fonts_get(uint16_t slot);

// Upload (0x11): begin, then every byte of the FVF file (in any chunks),
// then end once all `size` bytes were handed over. A new begin abandons an
// upload that never ended.
void fonts_upload_begin(uint16_t slot, uint32_t size);
void fonts_upload_data(const uint8_t *data, size_t n);
void fonts_upload_end(void);

// Delete (0x13): frees an uploaded font; empty and built-in slots are left
// alone (the latter logged).
void fonts_delete(uint16_t slot);

// Empties every uploaded slot (and abandons an upload): the mode switch does
// it. Built-in fonts stay.
void fonts_delete_all(void);
