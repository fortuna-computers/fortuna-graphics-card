# Open questions

- **Visual emulator on Windows: untested.** The Winsock branch in `comm_sdl.c` (`#ifdef _WIN32`) has never been compiled (no MinGW/MSVC here). Check it the first time someone builds on Windows, then remove this entry. Lives in: `src/comm/sdl/comm_sdl.c`, `platforms/sdl/CMakeLists.txt` (ws2_32).
- **Host pacing for double buffering over SPI.** Over TCP the skeleton waits for each VSYNC message; over SPI the Pi doesn't read the VSync/busy pins yet, so it paces at 59 Hz. Lives in: `tools/fortuna-host/skeleton.c` (`wait_frame`), `link_spi.c`.
- **Busy while booting (Pico).** The busy pin is driven high from `comm_init`, which runs after the video starts; before that it floats (the RP2350's default pull-down), so a host could see "ready" for the first moments after power-up. Andre adds a 10 kΩ pull-up to 3.3 V on the board (not 5 V: the host's input is 3.3 V); remove this entry once it is there. Lives in: `src/comm/pico2/comm_pico2.c` (`pins_start`), `platforms/pico2/main.c`.
- **Keypad Enter in terminal mode.** Provisional: sends LF (libvterm's choice in numeric keypad mode; xterm sends CR). Lives in: `src/terminal/keys.c`, `tests/test_terminal.c` (`test_keys`).
