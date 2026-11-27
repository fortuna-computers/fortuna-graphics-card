// Reference images (golden images) for tests: compare a framebuffer with a
// palette-colored PNG committed under tests/reference/.
//
// On mismatch a report PNG is written to the working directory
// (build/pc/tests/<name>.fail.png): expected | differences in red | actual.
// Set FORTUNA_UPDATE_REFS=1 to (re)write the references from the current
// output instead; look at the new PNGs before committing them.
#pragma once

#include "framebuffer/framebuffer.h"

// Compares fb with tests/reference/<name>.png. Logs why and returns false on
// any mismatch or error (missing file, wrong size, color not in the palette).
bool reference_match(const Framebuffer *fb, const char *name);

// The same, with explicit paths (used to test the helper itself).
bool reference_compare(const Framebuffer *fb, const char *expected_png, const char *report_png);

// Writes fb as a palette-colored PNG.
bool reference_save(const Framebuffer *fb, const char *png);
