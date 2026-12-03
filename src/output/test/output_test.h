// Test-emulator extras on top of output.h: capture the shown framebuffer,
// count the bells.
#pragma once

// Write what the screen shows (the framebuffer given to output_start, its
// shown buffer, with the mouse pointer on top) as a palette-colored PNG, or as
// text (one hex digit per pixel, one line per row). Return false, after
// logging the path, if the file cannot be written.
bool output_test_save_png(const char *path);
bool output_test_save_hex(const char *path);

// output_bell calls since output_start.
int output_test_bell_count(void);

// The row output_scan_row reports from now on, as if the video were
// sending it (OUTPUT_SCAN_BLANKING: blanking; OUTPUT_NO_BEAM, the default:
// no beam): for tests of drawing timed to the beam.
void output_test_set_scan_row(int row);
