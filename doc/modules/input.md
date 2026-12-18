# Input module (virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [done](../tasks-done.md) section 2.

- USB keyboard and mouse on the card (TinyUSB in host mode on the native USB port, with a hub for keyboard and mouse).
- In the emulator, SDL3.
- Produces standardized events.
- Hot-plug: keyboard and mouse can be connected and disconnected while the card runs. The card immediately updates the keyboard/mouse connected bits (info query) and shows or hides the pointer (in both modes; the host can keep it hidden with 0xF2).
- Key repeat: USB keyboards do not repeat keys themselves, so the card does it: repeat starts after 0.5 s and runs at about 30 per second. Fixed values, not configurable in the menu. Terminal mode only: in graphics mode the host receives just one pressed and one released event per key, and handles repeat itself if needed. The last key pressed repeats (modifiers and lock keys never do); it stops when it is released, when another key is pressed, or when a modifier goes down or up (so a stale Ctrl or Shift is never repeated). Lives in the terminal module (`terminal_poll`, counted in VSyncs: 30, then every 2).
- Keyboard LEDs (Caps Lock, Num Lock, Scroll Lock): the card tracks lock state and updates the keyboard LEDs itself, in both modes.
- Pointer speed: one pixel per mouse unit, no acceleration, pointer always kept inside the screen. Starting point, to be tuned after observing how it behaves.

## Keyboard layouts

Used in both modes: terminal input and the translated character in graphics-mode key events.

- Configurable keyboard layouts (e.g. US, US International, ABNT2, with dead keys). Layouts are not parsed on the card: a PC tool (`tools/xkb-convert`, `make layouts`, task 12.3) converts Linux XKB layouts (xkeyboard-config, pc105) into tables checked in as C in `src/input/layouts/`. Each table maps every USB HID key code to a character at four levels (normal, Shift, AltGr, Shift+AltGr), about 1.2 KB per layout, plus one dead-key table shared by all layouts (~520 entries, 3 KB). Only the converter needs libxkbcommon.
- Default layout on first boot: US. Built-in layouts in version 1 (label in the setup menu = XKB layout): US = `us`, US Intl = `us(intl)`, ABNT2 = `br`, UK = `gb`, German = `de`, French = `fr`, Spanish = `es`, Italian = `it`, Portuguese = `pt`. All use the Latin alphabet, covered by the 7x14 font. Layouts needing other alphabets (e.g. Russian, Japanese) are left out until fonts support them.
- Shift, AltGr and the locks follow XKB's key types: Caps Lock acts as Shift on letters (on some keys also on the AltGr levels, e.g. US Intl AltGr+e: é/É); keypad digits need Num Lock on and Shift up. Right Alt is AltGr on layouts that have one (then it isn't Alt). The converter checks every key against XKB with every combination of Shift, AltGr, Caps and Num Lock and lists the differences: what's left is XKB's Caps Lock case conversion of characters with no uppercase level (French é on the digit row, Italian ò, German ß; see OPEN_QUESTIONS.md).
- Dead keys: composed on the card, in both modes. A dead key's press (and release) gives no character; the next key's press gives the composed one (´ then a = á), and so does its release. Dead key + Space or the dead key twice gives the accent (as the en_US Compose file: US Intl ' + Space = '). A key that doesn't compose gives its own character and the accent is dropped (as XKB); a second dead key waits in place of the first. Modifier and lock keys leave a waiting dead key alone; Ctrl or Alt held, a key with no character (arrows, F-keys) or a new layout drops it. In the tables a dead key's character is the combining mark of its accent (U+0300-U+036F); the shared table maps mark + base to the result, from the XKB Compose file (en_US.UTF-8), keeping only marks and bases the built-in layouts can type. One override: ´ then c gives ç (as Windows' US International and pt_BR), not the Compose file's ć; it applies to every layout with a dead acute (`OVERRIDES` in `tools/xkb-convert/compose.c`).

## Related

- Layout selection in the setup menu: [terminal.md](terminal.md); in graphics and GUI mode, the input module's own setup menu (Ctrl+F12, task 13.12, `src/input/graphics_setup.c`): a Core 1 box overlay with Aspect ratio and Keyboard, see [protocol.md § Setup menu](../protocol.md#setup-menu-ctrlf12)
- Event format sent to the host: [protocol.md § Events](../protocol.md#events)
