# Input module (virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [tasks](../tasks.md) section 2.

- USB keyboard and mouse on the card (TinyUSB in host mode on the native USB port, with a hub for keyboard and mouse).
- In the emulator, SDL3.
- Produces standardized events.
- Hot-plug: keyboard and mouse can be connected and disconnected while the card runs. The card immediately updates the keyboard/mouse connected bits (info query) and shows or hides the pointer (in both modes; the host can keep it hidden with 0xF2).
- Key repeat: USB keyboards do not repeat keys themselves, so the card does it: repeat starts after 0.5 s and runs at about 30 per second. Fixed values, not configurable in the menu. Terminal mode only: in graphics mode the host receives just one pressed and one released event per key, and handles repeat itself if needed. The last key pressed repeats (modifiers and lock keys never do); it stops when it is released, when another key is pressed, or when a modifier goes down or up (so a stale Ctrl or Shift is never repeated). Lives in the terminal module (`terminal_poll`, counted in VSyncs: 30, then every 2).
- Keyboard LEDs (Caps Lock, Num Lock, Scroll Lock): the card tracks lock state and updates the keyboard LEDs itself, in both modes.
- Pointer speed: one pixel per mouse unit, no acceleration, pointer always kept inside the screen. Starting point, to be tuned after observing how it behaves.

## Keyboard layouts

Used in both modes: terminal input and the translated character in graphics-mode key events.

- Configurable keyboard layouts (e.g. US, US International, ABNT2, with dead keys). Layouts are not parsed on the card: a PC tool converts Linux XKB layouts into compact tables embedded in flash. Each table maps every USB HID key code to a character at four levels (normal, Shift, AltGr, Shift+AltGr), about 1 KB per layout, plus a small dead-key table.
- Default layout on first boot: US. Built-in layouts in version 1: US, US International, Brazilian ABNT2, UK, German, French, Spanish, Italian and Portuguese (Portugal). All use the Latin alphabet, covered by the 7x14 font. Layouts needing other alphabets (e.g. Russian, Japanese) are left out until fonts support them.

## Related

- Layout selection in the setup menu: [terminal.md](terminal.md)
- Event format sent to the host: [protocol.md § Events](../protocol.md#events)
