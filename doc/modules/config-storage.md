# Configuration and storage module (virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [done](../tasks-done.md) section 4.

- Saves settings to flash (to a file in the emulator).
- Saved settings: terminal font, keyboard layout, UART speed, resolution, cursor shape and blinking, bold style, italic style, bell type (visual or audible), default terminal colors (text and background, card colors; default white on black), the card color gray shows as, and the insets (rows and columns; version 2).
- Settings are written to flash only when the user leaves the setup menu, and only if something changed, to limit flash wear.
- Stored settings include a format version number and a checksum. The format is backward compatible: new fields are always appended at the end and existing fields never move. When newer firmware reads an older version, it keeps the existing values and fills the new fields with defaults. The card falls back to all defaults only if the checksum fails (e.g. a write interrupted by power loss).

## Implementation

- `src/config/config_storage.h` (virtual): keeps one blob per area: `CONFIG_AREA_SETTINGS` (up to 256 bytes, the start of the block) and `CONFIG_AREA_MONITORS` (up to 120 bytes, the end of the block, so new settings never reach it). Backends: `pico2/` (last flash sector: settings at its start, monitors in its last 128 bytes; a write erases the sector and programs both back), `file/` (SDL: `fortuna.cfg` and `fortuna.cfg.monitors`, `--config FILE`), `wasm/` (localStorage `fortuna.config` and `fortuna.monitors`), `test/` (RAM, with hooks for tests).
- Aspect ratio per monitor (task 14.5): `src/config/monitors.c`, format in `config.h`: the setup menu's choice for up to 12 monitors, known by their EDID maker and product codes (every unit of a model has the same panel; serial numbers are often blank), most recently chosen first. Written only when the list changes. The settings' own aspect ratio field (version 3) is the one for monitors without EDID. Power-on rule and the setup item: `src/terminal/monitor.{h,c}`.
- `src/config/config.h` (shared): `config_load` / `config_save` of `TerminalSettings`; format in the header comment. Adding a setting: append it to `encode_payload` and `decode_payload` in `config.c`, bump `CONFIG_VERSION`, extend `tests/test_config.c`.
- The terminal loads on its first start and saves when the setup menu closes.

## Related

- Setup menu: [terminal.md](terminal.md)
