// The card's fixed 16-color palette, in ANSI order so terminal colors map
// directly onto it. PROVISIONAL RGB values (standard VGA text colors); the
// real ones depend on the VGA resistors. See doc/OPEN_QUESTIONS.md.
#pragma once

#include <stdint.h>

// 0xRRGGBB per color index.
extern const uint32_t fb_palette[16];
