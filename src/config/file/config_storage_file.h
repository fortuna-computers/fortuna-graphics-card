// SDL emulator's settings storage: a file (default fortuna.cfg in the
// current directory; --config sets another).
#pragma once

// Call before the terminal starts. The string must outlive the program.
void config_storage_file_set_path(const char *path);
