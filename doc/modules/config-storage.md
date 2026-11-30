# Configuration and storage module (virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [done](../tasks-done.md) section 4.

- Saves settings to flash (to a file in the emulator).
- Saved settings: terminal font, keyboard layout, UART speed, resolution, cursor shape and blinking, bold style, italic style, bell type (visual or audible), default terminal colors (text and background, card colors; default white on black), the card color gray shows as, and the insets (rows and columns; version 2).
- Settings are written to flash only when the user leaves the setup menu, and only if something changed, to limit flash wear.
- Stored settings include a format version number and a checksum. The format is backward compatible: new fields are always appended at the end and existing fields never move. When newer firmware reads an older version, it keeps the existing values and fills the new fields with defaults. The card falls back to all defaults only if the checksum fails (e.g. a write interrupted by power loss).

## Implementation

- `src/config/config_storage.h` (virtual): keeps one blob of up to 256 bytes. Backends: `pico2/` (last flash sector), `file/` (SDL: `fortuna.cfg`, `--config FILE`), `wasm/` (localStorage), `test/` (RAM, with hooks for tests).
- `src/config/config.h` (shared): `config_load` / `config_save` of `TerminalSettings`; format in the header comment. Adding a setting: append it to `encode_payload` and `decode_payload` in `config.c`, bump `CONFIG_VERSION`, extend `tests/test_config.c`.
- The terminal loads on its first start and saves when the setup menu closes.

## Related

- Setup menu: [terminal.md](terminal.md)
