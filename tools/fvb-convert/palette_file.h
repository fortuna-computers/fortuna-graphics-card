// The card palette as a JASC-PAL text file, the palette format GrafX2 (and
// Paint Shop Pro) load, so images can be drawn in the card's colors.
#pragma once

#include <stdio.h>

// Writes the header and one "R G B" line per color index, LF line endings.
// Returns false on a write error.
bool palette_write_jasc(FILE *file);
