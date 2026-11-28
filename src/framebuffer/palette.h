// The card's fixed 16-color palette, set by the VGA resistor DAC (same
// circuit as fortuna-vga). The color index is the pin pattern:
// bit 3 = red, bits 2..1 = green (2-bit DAC), bit 0 = blue.
// RGB values from fortuna-vga's tools/images/dacpal.py with the schematic's
// resistors (R 270, G-hi 470, G-lo 1200, B 390 ohms into 75 ohms), except
// where palette.c says an entry was tuned by eye to match the VGA monitor.
#pragma once

#include <stdint.h>

// 0xRRGGBB per color index.
extern const uint32_t fb_palette[16];
