// The built-in fonts, in font slots 0-4 (fonts.c). Generated from the sheets
// in data/fonts/ by `make fonts` (fvf-convert --c) into src/fonts/builtin/:
// const data, so it stays in flash on the Pico.
#pragma once

#include "font.h"

extern const Font font_fortuna;   // 7x14, the default (drawn by Andre)
extern const Font font_toshiba;   // 8x15
extern const Font font_vga;       // 8x16
extern const Font font_ibm;       // 8x16
extern const Font font_tiny5;     // 6x9 (Tiny5 Mono, SIL OFL)
