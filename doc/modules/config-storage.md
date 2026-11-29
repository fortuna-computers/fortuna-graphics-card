# Configuration and storage module (virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [tasks](../tasks.md) section 4.

- Saves settings to flash (to a file in the emulator).
- Saved settings: terminal font, keyboard layout, UART speed, resolution, cursor shape and blinking, bold style, italic style, bell type (visual or audible), default terminal colors (text and background, card colors; default white on black), and the card color gray shows as.
- Settings are written to flash only when the user leaves the setup menu, and only if something changed, to limit flash wear.
- Stored settings include a format version number and a checksum. The format is backward compatible: new fields are always appended at the end and existing fields never move. When newer firmware reads an older version, it keeps the existing values and fills the new fields with defaults. The card falls back to all defaults only if the checksum fails (e.g. a write interrupted by power loss).

## Related

- Setup menu: [terminal.md](terminal.md)
