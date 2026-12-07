# Open questions

- **Visual emulator on Windows: untested.** The Winsock branch in `comm_sdl.c` (`#ifdef _WIN32`) has never been compiled (no MinGW/MSVC here). Check it the first time someone builds on Windows, then remove this entry. Lives in: `src/comm/sdl/comm_sdl.c`, `platforms/sdl/CMakeLists.txt` (ws2_32).
- **Host pacing for double buffering over SPI.** Over TCP the skeleton waits for each VSYNC message; over SPI the Pi doesn't read the VSync/busy pins yet, so it paces at 59 Hz. Lives in: `tools/fortuna-host/skeleton.c` (`wait_frame`), `link_spi.c`.
- **Double click on a move zone (title bar).** The card drags on a move-zone press and sends no button event, so a WM can't see a double click on a title bar (the usual "maximize"). Provisional: not reported. Possible fix: send the second press of a double click on a move zone as a mouse-button event (frame part) instead of starting a drag. Lives in: `src/comm/input_events.c` (`send_button`, `double_click`); `protocol.md` § Events.
