// The card's fixed 16-color palette, set by the VGA resistor DAC (same
// circuit as fortuna-vga). The color index is the pin pattern:
// bit 3 = red, bits 2..1 = green (2-bit DAC), bit 0 = blue.
// RGB values from fortuna-vga's tools/images/dacpal.py with the schematic's
// resistors (R 270, G-hi 470, G-lo 1200, B 390 ohms into 75 ohms), except
// where palette.c says an entry was tuned by eye to match the VGA monitor.
#pragma once

#include "framebuffer.h"
#include "pointer.h"

#include <stdint.h>

// 0xRRGGBB per color index.
extern const uint32_t fb_palette[16];

// Converts the whole framebuffer to bytes for PC displays and PNG files:
// R, G, B per pixel (channels 3) or R, G, B, 0xFF (channels 4), row by row
// with no padding. out holds width * height * channels bytes.
// fb_to_rgb converts the buffer being drawn (what fb_get_pixel reads);
// fb_shown_to_rgb the one on screen. They differ only with double buffering.
void fb_to_rgb(const Framebuffer *fb, uint8_t *out, int channels);
void fb_shown_to_rgb(const Framebuffer *fb, uint8_t *out, int channels);

// What the screen shows: the shown buffer with the FPS overlay and the
// pointer (as fb_pointer_frame took it) on top.
void fb_screen_to_rgb(const Framebuffer *fb, FbPointerFrame pointer, uint8_t *out, int channels);
