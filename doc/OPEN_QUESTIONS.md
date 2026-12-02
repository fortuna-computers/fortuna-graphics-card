# Open questions

- **Visual emulator on Windows: untested.** The Winsock branch in `comm_sdl.c` (`#ifdef _WIN32`) has never been compiled (no MinGW/MSVC here). Check it the first time someone builds on Windows, then remove this entry. Lives in: `src/comm/sdl/comm_sdl.c`, `platforms/sdl/CMakeLists.txt` (ws2_32).
- **Host pacing for double buffering over SPI.** Over TCP the skeleton waits for each VSYNC message; over SPI the Pi doesn't read the VSync/busy pins yet, so it paces at 59 Hz. Lives in: `tools/fortuna-host/skeleton.c` (`wait_frame`), `link_spi.c`.
- **2026-12-02 — GUI mode (task 17), proposed protocol and design gaps:** 16 questions (event layouts per mode, zone sets, event queue memory, close requested, …) listed in [gui.md § Open questions](modules/gui.md#open-questions); the protocol there waits for Andre's approval before it goes into `protocol.md`. Lives in: `doc/modules/gui.md`.
