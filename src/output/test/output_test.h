// Test-emulator extras on top of output.h: capture the shown framebuffer,
// count the bells.
#pragma once

// Write the framebuffer shown by output_start as a palette-colored PNG, or as
// text (one hex digit per pixel, one line per row). Return false, after
// logging the path, if the file cannot be written.
bool output_test_save_png(const char *path);
bool output_test_save_hex(const char *path);

// output_bell calls since output_start.
int output_test_bell_count(void);
