# Corner cases

Situations that should come up in about 1% of uses or fewer. The card handles each in a known, simple way. If one ever bites, the fix is noted, so nobody has to dig it out again. These aren't open questions (`OPEN_QUESTIONS.md`): the current behavior is accepted, and changing it needs a real case first.

Each entry: the situation, what the card does, the fix if it ever matters, and where it lives.

## Input

- **USB mouse with an unusual report layout.** Mice are put in report protocol and read with the boot layout (buttons, x, y, wheel as signed bytes), as fortuna-vga does. A mouse whose reports start with a report ID, or use 12/16-bit movement (some gaming mice, some wireless receivers), would move erratically or report wrong buttons. Fix: parse the mouse's report descriptor. Lives in: `src/input/pico2/input_pico2.c`.
- **More than 6 keys held at once.** Keyboards are switched to the boot protocol (6-key rollover); reports with the rollover error code are skipped, so a 7th key held at the same time is ignored. If the switch fails, the reports are read as boot reports anyway. Fix: read the keyboard's report protocol (descriptor parsing, as for the mouse). Lives in: `src/input/pico2/input_pico2.c`.
- **German AltGr + `<>` (dead_belowmacron).** It has no combining mark in our list, so that key level gives no character (XKB would put a macron under the next letter: ḇ). Fix: add the mark to `dead_marks` and regenerate the layouts. Lives in: `tools/xkb-convert/xkb_layout.c` (`dead_marks`).

## Memory

- **RAM map with the heap almost full (Pico, graphics mode).** The map's picture (~3 KB, RLE) and a 1.7 KB drawing strip are malloc'd when it opens, out of the 16 KB the slot arena leaves. If other mallocs took most of it, the map doesn't open and logs "framebuffer: no memory for the box overlay". Fix: raise `FORTUNA_HEAP_RESERVE`. Lives in: `src/framebuffer/box_overlay.c`.
- **RAM map figures go stale.** They are taken when it opens; a mode switch or upload while it is open doesn't update them (close and reopen). Fix: rebuild the picture when the figures change. Lives in: `src/memmap/memmap.c`.
- **RAM map in 640x480 double buffer on the emulators.** The emulators' slot arena has a fixed size (a Pico 2's free memory at 640x480 single), so framebuffer + arena add up past the RAM; the bar is scaled to the sum and free heap shows 0. The Pico's arena shrinks instead. Fix: size the emulators' arena per mode. Lives in: `src/sysinfo/emulator/`, `src/memmap/memmap.c`.
- **Something mallocs more than 16 KB in graphics mode (Pico).** The slot memory arena takes the rest of the heap and leaves 16 KB (`FORTUNA_HEAP_RESERVE`) for other mallocs at run time. Nothing needs more today; terminal mode releases the arena for libvterm (~110 KB). Fix: raise the reserve. The sign to look for is an out-of-memory log in graphics mode. Lives in: `cmake/fortuna.cmake`, `src/framebuffer/slot_memory.c`.

## Video

- **Demo started from GP10 on a 16:9 monitor.** The power-on aspect ratio (the setup menu's choice saved for the monitor, or Auto from its EDID) is worked out when the terminal first starts, and the GP10 demo never starts it, so the demo goes out on the 4:3 signal (stretched on a 16:9 monitor). Tab on the demo's menu switches to 16:9 until reboot. Fix: work out the power-on aspect ratio at power-on, before the demo. Lives in: `src/terminal/terminal.c` (`load_settings`), `src/terminal/monitor.c` (`monitor_power_on_aspect`), `platforms/pico2/main.c`.
- **Host sets 4:3 (0x02) while the saved terminal resolution is 16:9.** Entering terminal mode then uses the 4:3 resolution with the same rows (848x480 -> 640x480, logged), and closing the setup menu saves that. Fix: keep the saved resolution apart from the one in use. Lives in: `src/terminal/terminal.c` (`terminal_start`).

## GUI mode

- **A window's visible area needs more than 64 rectangles.** Visible regions are computed into a 64-rectangle scratch buffer; when an odd pile of overlapping windows needs more, rectangles are merged without ever covering another window, so a few visible pixels of that window go undrawn until its next Expose. Fix: a bigger `GUI_REGION_BOXES`, or X11-style banded regions. Lives in: `src/gui/region.c`.
- **A window placed by the card is larger than the screen minus the cascade step.** It goes at the cascade's start (step, step) anyway and runs off the right or bottom edge; the WM can configure it (task 17.6). Fix: place it at (0, 0), or shrink it to fit. Lives in: `src/gui/windows.c` (`place`).
- **A "configured" event lost to a full event queue.** It is not an Expose, so a full queue drops it like any other event (oldest first); a host that sent a default size then doesn't know the window's size until it asks again (nothing answers that yet). Needs about 600 events unread. Fix: keep "configured" like Exposes (never dropped). Lives in: `src/comm/gui_commands.c`, `src/comm/events.c`.

- **A grab's window, or a held key's window, destroyed before the release.** The release (and the grab's other mouse events until every button is up) is dropped and logged: the host destroyed the window, so it knows (Andre, task 17.7). Fix if a host ever needs it: send them tagged with the old id. Lives in: `src/comm/input_events.c` (`grab_target`, `key_window`).
- **More than 16 keys held at once in GUI mode.** The card remembers the window of 16 held keys (a boot keyboard sends 6 plus the modifiers); a 17th key's release goes to the focused window instead of its press's. Fix: a bigger `HELD_KEYS`. Lives in: `src/comm/input_events.c`.
- **The WM configures a window while the card resizes it.** The band's dragged edges keep following the pointer from where they were at the press; the other edges jump to the window's new place, so the band can look odd for the rest of that resize (and the request carries that mix). Fix: restart the resize from the new geometry, or end it. Lives in: `src/comm/resize.c` (`band_now`).

- **A double-buffered window grows past the memory left.** A configure or insets change that makes the client area larger frees its buffers and asks for bigger ones; if they don't fit, the window becomes single-buffered (logged) and gets Exposes like any window; its later 0x9C only wait for the VSync, and drawing goes to the screen (flicker). The host sees the memory in the info query and can turn 0x9B on again when it fits (after freeing uploads, or 0xF4). Fix if it matters: keep the old buffers when the new ones don't fit and reject the configure for them, or report it with an event. Lives in `resize_buffers` (`src/gui/windows.c`).
- **Two double-buffered windows animating at once.** Each 0x9C waits for a VSync of its own, so two windows swapped one after the other show at 30 fps each. Fix if it matters: a swap command taking several windows, flipped at the same VSync. Lives in `src/comm/frames.c`.
- **Scroll in a window cut into many pieces.** GUI mode's 0x2E copies where source and destination both show, box against box; past 64 boxes (a window under many others) nothing is copied: the whole area shown is filled with the color and everything whose source lies in the area is exposed (more repainting than needed, logged). A back buffer is one box, so it never happens there. Lives in `scroll_shown` (`src/gui/windows.c`).

## Terminal

- **Pasting a whole screen on the Pico.** A paste goes out with the UART's blocking write, so Core 0 waits until it is sent: about 0.3 s for a full 91x34 screen at 115200 baud (UART input keeps arriving in the RX interrupt's queue meanwhile; SPI isn't used in terminal mode). Fix: a TX queue drained by an interrupt. Lives in: `src/comm/pico2/comm_pico2.c` (`comm_uart_write`), `src/terminal/terminal.c` (`paste`).

## Hardware

- **Two 5 V sources connected at once.** The card can be powered through J3 pin 1 (host), J5 pin 4 (UART) or the Adafruit CH334F hub's USB-C (its USBHOST 5V pin is on +5 V, behind the hub's 2 A polyfuse); all three are wired straight to +5 V. Rule: one source at a time (a charger or power-only cable on the hub's USB-C, never a PC: its D+/D- are the Pico's host lines). Two supplies that are both on usually just let the higher one carry the load. If one side is off, the card powers it backwards (for example, it tries to boot the bench Pi through J3). Fix: 1N5817/SS14 Schottky diodes on J3 pin 1 and J5 pin 4 (anode at the connector, about 0.3 V drop), or jumpers. The hub pin needs no diode: it also feeds the downstream ports. Lives in: `schematic/fortuna-vga.kicad_sch`.
