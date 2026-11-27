# Input module (virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [tasks](../tasks.md) section 2.

- USB keyboard and mouse on the card (TinyUSB in host mode on the native USB port, with a hub for keyboard and mouse).
- In the emulator, SDL3.
- Produces standardized events.
- Hot-plug: keyboard and mouse can be connected and disconnected while the card runs. The card immediately updates the keyboard/mouse connected bits (info query) and, in terminal mode, shows or hides the pointer.
- Key repeat: USB keyboards do not repeat keys themselves, so the card does it: repeat starts after 0.5 s and runs at about 30 per second. Fixed values, not configurable in the menu. Terminal mode only: in graphics mode the host receives just one pressed and one released event per key, and handles repeat itself if needed.
- Keyboard LEDs (Caps Lock, Num Lock, Scroll Lock): the card tracks lock state and updates the keyboard LEDs itself, in both modes.
- Pointer speed: one pixel per mouse unit, no acceleration, pointer always kept inside the screen. Starting point, to be tuned after observing how it behaves.

## Related

- Keyboard layout tables (format and converter): [terminal.md](terminal.md)
- Event format sent to the host: [protocol.md § Events](../protocol.md#events)
