# SPI protocol and command reference

Part of the Fortuna requirements; see [overview](overview.md). This is the interface between host and card: changes need Andre's approval.

## General rules

- Bytecode based: one byte identifies the command, and each command has its own parameter format.
- No generic length field: variable-length commands already state their own size (text length, number of points or pixels, file size, width and height). Version compatibility is checked via the protocol version in the info query.
- Most commands have no response. The card only sends data to the host for info responses, screenshot chunks and events.
- Every ready response asserts the interrupt pin.
- Multi-byte values are little endian.
- Protocol version number (info query): 8, since the dotted line, dotted rectangle and bevel rectangle (0x2F–0x31); 7 since the "aspect ratio changed" event (12) from the setup menu of graphics and GUI mode; 6 since a double click on a move zone is sent (see Double click below); 5 since double-buffered windows (0x9B, 0x9C), frame events (0x9D, event 11) and scroll in GUI mode; 4 since the screenshot read-back (0x03, 0x04, event 10); 3 since set clip (0x9A) and the double-click flag; 2 since GUI mode's commands and the event format with a type byte, flags byte and window; 1 before (one header byte, 0xF1). Not the same thing as the "Version 2" feature set at the end of this file.

## Command groups

### Opcode ranges

| Range | Group |
| --- | --- |
| 0x00–0x0F | Info, initialization and screenshot |
| 0x10–0x1F | Upload |
| 0x20–0x5F | Framebuffer drawing (0x40 opcodes) |
| 0x60–0x7F | 3D graphics (0x20 opcodes, version 2) |
| 0x80–0x8F | Surfaces (version 2) |
| 0x90–0x9D | GUI mode: windows (0x9D also in graphics mode) |
| 0x9E–0xEF | Reserved |
| 0xF0–0xFF | Special commands |

### Info (0x00)

Query command. The response is not sent directly: it goes into the event queue as an info event (type 3, then the flags byte, 0), followed by these 20 bytes, and reaches the host through the event stream like any other event:

| Field | Size | Description |
| --- | --- | --- |
| Protocol version | 1 byte | Command language version |
| Current mode and resolution | 1 byte | Same format as the mode-switch byte |
| Total memory | 32 bits | Total RAM, in bytes (520 KB on the Pico 2) |
| Available memory | 32 bits | Total free memory, in bytes |
| Largest free block | 32 bits | Largest contiguous free block, in bytes; the biggest upload that fits |
| Resolution capabilities | 16 bits | Low byte = resolutions supported with single buffer; high byte = resolutions supported with double buffer. Same bit order in both (bit r = resolution code r of the mode-switch byte: bits 0–2 = the 4:3 resolutions, bits 3–5 = the 16:9 ones, reported only while the monitor is set to 16:9 (0x02); other bits reserved, up to 8 resolutions) |
| Device capabilities | 1 byte | Bit 0 = keyboard connected, bit 1 = mouse connected, bits 2–4 = output type (0 = VGA, 1 = DVI, 2 = emulator, others reserved), bit 5 = GUI mode's windows can be double-buffered (0x9B; set on every card with protocol version 5 or later), bits 6–7 reserved |
| Maximum SPI clock | 16 bits | In kHz (1200 on the Pico 2: drawing keeps up with the link up to about 1.7 MHz without a busy pin; slower chips report less) |
| Maximum windows | 1 byte | GUI mode's windows, root included (`FORTUNA_GUI_MAX_WINDOWS`); 0 = this card has no GUI mode (32 by default) |

### Initialization (0x01 — mode switch)

One parameter byte:

- Upper 4 bits (mode): 0 = terminal, 1 = graphics with single buffer, 2 = graphics with double buffer, 3 = GUI mode (single buffer plus windows, see [GUI mode](#gui-mode); same resolutions as single buffer; rejected while the card reports 0 maximum windows), others reserved. Double buffering doubles framebuffer memory (e.g. about 76 KB at 320x240); the card rejects it if memory is insufficient.
- Lower 4 bits (resolution): 0 = 640x480, 1 = 640x240, 2 = 320x240 (4:3); 3 = 848x480, 4 = 848x240, 5 = 424x240 (16:9); others reserved. Codes 3–5 need the monitor set to 16:9 (0x02); otherwise the switch is rejected like any resolution the output cannot show. On a 16:9 monitor, codes 0–2 are shown pillarboxed: the 4:3 picture centered on an 848x480 signal with 104 black pixels on each side; the framebuffer and its memory are the same as on a 4:3 monitor. When the host switches to terminal mode, the resolution bits are ignored: the terminal always uses the resolution saved in the setup menu.
- The switch clears the screen. A rejected switch (reserved values, not enough memory) is logged and leaves the card in its previous mode; the host sees the mode in the info query.
- In terminal mode the card runs only info (0x00), mode switch (0x01), aspect ratio (0x02), screenshot next (0x04, which answers an empty last chunk there), demo (0xF0), echo (0xF3) and no-op (0xFF). Every other command is read in full, so the stream stays in sync, then dropped and logged; no event is sent. Keyboard and mouse go to the terminal, so no keyboard or mouse events are sent either.

### Monitor aspect ratio (0x02)

One parameter byte: 0 = 4:3, 1 = 16:9. Other values are rejected and logged.

- Tells the card the shape of the monitor. On 4:3 the card sends a 640x480 signal and offers resolutions 0–2; on 16:9 it sends an 848x480 signal and offers 0–5, with 0–2 pillarboxed (see the mode switch).
- Lasts until reboot, or until the user changes it in a setup menu (event 12 in graphics and GUI mode, see [Setup menu](#setup-menu-ctrlf12)). At power-on the card uses the setup menu's choice ("Aspect ratio") saved for that monitor, known by its EDID maker and product codes (task 14.5); Auto, the monitor's shape from its EDID (task 14.2), when it has none; and the value saved for monitors without EDID when the monitor doesn't answer. On the demo's menu, Tab switches between 4:3 and 16:9 the same way, until reboot. The host command always overrides it, since some monitors, switches and adapters report a wrong EDID. The command never saves the value.
- Takes effect at once, in graphics and terminal mode. While a 4:3 resolution is shown, only the signal changes (pillar bars on or off); the framebuffer, its contents and the slots stay as they are. While a 16:9 resolution is shown, 4:3 is rejected and logged: the host switches to a 4:3 resolution first.
- The info query shows the result in the resolution capabilities (bits 3–5).

### Screenshot (0x03 start, 0x04 next)

Reads the screen back as an FVB file ([images.md](modules/images.md#image-format--fvb-fortuna-vga-bitmap)), in chunk events the host asks for one at a time, so keyboard and mouse events keep flowing between them.

| Opcode | Command | Parameters |
| --- | --- | --- |
| 0x03 | Screenshot start | x, y, width, height (16 bits each, unsigned; all four 0 = the whole screen) |
| 0x04 | Screenshot next | none; the card answers with one screenshot chunk event (type 10) |

- What is captured: the screen as the monitor shows it, at the framebuffer's own resolution (640x240 stays 640x240; no pillar bars): with double buffering the buffer on screen, in GUI mode the windows as composed. Never the mouse pointer, the FPS overlay, the RAM map or the resize rubber band (they are drawn over the picture, not into it). The same picture as the emulator's Ctrl+Shift+F11 screenshot.
- The rectangle is clipped to the screen. Nothing left (x or y past the screen's edge, width or height 0 but not all four): logged, no capture.
- The file: the FVB header (transparent color 255), then the rows, RLE or raw: at the start the card counts how large the RLE data would be and takes RLE when it is smaller than raw. Each chunk carries up to 240 bytes of the file, in order, the header first; every chunk but the last is full.
- The card reads the framebuffer row by row as the chunks go out; no copy of the screen is kept. If the screen changes during the capture, later rows show the newer picture (and the format chosen may no longer be the smaller one; the file is still valid).
- Start while a capture runs restarts it (logged). A capture the host stops asking for stays until the next start, mode switch (0x01, also a rejected one) or demo (0xF0), which drop it.
- Next with no capture running (none started, already finished, the rectangle off the screen, dropped by a mode switch) answers an empty last chunk (length 0), logged, so the host never waits for an answer that won't come.
- Terminal mode: start is dropped and logged, like other commands there; next runs (answering an empty last chunk).

Screenshot chunk event (type 10): type, flags (bit 6 = last chunk; bits 3..0 modifiers, 0 here), length (1 byte, 0–240), then that many bytes of the file. 3–243 bytes. The host writes the data of every chunk out in order until one has the last flag; the result is the FVB file. `fvb-convert --to-png FILE.fvb FILE.png` turns it into a PNG.

### Upload

- 0x10 image (FVB), 0x11 font (FVF).
- Parameters: slot (16 bits, chosen by the host), file size (32 bits), then the whole file.
- No response.
- 0x12 delete image slot, 0x13 delete font slot: parameter is the slot (16 bits); frees its memory.
- Slot numbers are 16 bits in every command that uses them (upload, delete, text, image, advanced image). Image slots are 0–1023; an upload to a higher slot is rejected, drawing or deleting it does nothing.
- Font slots are 0–15. Slots 0–7 hold the built-in fonts (0 = fortuna 7x14, the default; 1 = toshiba 8x15; 2 = vga 8x16; 3 = ibm 8x16; 4 = tiny5 6x9; 5–7 empty for now): they cannot be uploaded into or deleted. The host uploads fonts into slots 8–15; higher slots are rejected.
- An upload into a slot that holds an image or font is rejected: the host deletes the slot first (0x12, 0x13). Deleting an empty slot does nothing.
- The host is responsible for checking available memory (info query) before uploading. If an upload does not fit, the card silently discards it; no error event is sent. The same goes for a bad file (wrong magic, version or format, a size that does not match the header, RLE runs that cross a row or do not fill the image exactly): the card reads and drops all of its bytes, so the command stream stays in sync, logs why, and the slot stays empty.
- A mode switch empties every image slot and font slots 8–15 (the built-in fonts stay), even if it is then rejected for memory. A switch rejected for reserved values or a resolution the output cannot show leaves the slots alone.

### Events

- Asynchronous event stream (no fetch command): SPI is full duplex, so for every byte the host sends, it receives one from the card. The card sends queued events back-to-back in this return stream, or 0xFF when it has nothing to send. When the host has no command to send but wants to read, it sends 0xFF no-ops. The host recognizes an event by its first byte (never 0xFF) and knows the rest of its length from the type, so 0xFF bytes inside an event are not confused with idle. The interrupt stays asserted while the queue is not empty.
- Mouse-motion events are disabled by default; they are turned on or off per window with 0x96 (in graphics mode, for window 0).
- Event queue: a byte ring of `FORTUNA_EVENT_QUEUE_BYTES` (CMake, 8 KB by default) holding events back to back, in every mode: about 600–1300 events depending on their mix. When an event doesn't fit, the oldest events are dropped to make room (logged). In GUI mode Expose events are never dropped (see [gui.md](modules/gui.md#window-changes-and-exposure)).

Event format, the same in every mode:

- First byte: the **type** (0–254; 255 is never used, so an event never starts with 0xFF). Second byte: the **flags**: bit 6 last chunk (screenshot chunks only), bit 5 double click (mouse-button presses only, see below), bit 4 pressed (1) / released (0), bits 3..0 modifiers (bit 0 Shift, bit 1 Ctrl, bit 2 Alt, bit 3 Super), bit 7 reserved (0). Modifiers apply to all event types.
- Every event is at most 243 bytes (a full screenshot chunk), so a host can store each one with a length byte.
- Keyboard and mouse events always carry their **window** (16 bits); mouse events also the **part** (1 byte: 0 = client, 1 = frame) and coordinates in that part. Outside GUI mode the whole screen is window 0, part client, in screen coordinates, so the layouts don't depend on the mode.

| Type | Event | Layout after type and flags | Size |
| --- | --- | --- | --- |
| 0 | Keyboard | window (16 bits), key code, character (1–4 bytes UTF-8, a zero byte for none) | 6–9 bytes |
| 1 | Mouse button | window, part, button, X, Y (signed, in the part's coordinates) | 10 bytes |
| 2 | Mouse motion | window, part, X, Y (signed, in the part's coordinates), relative X, Y (signed), buttons (1 byte) | 14 bytes |
| 3 | Info response | the info fields (20 bytes) | 22 bytes |
| 4 | Echo | the byte sent with 0xF3 | 3 bytes |
| 5 | Expose | window, part, X, Y (signed), width, height, count (1 byte: Exposes still to come for this window, 0 = last) | 14 bytes |
| 6 | Configured | window, X, Y (signed), width, height: the geometry the card chose (automatic placement, move by drag); after a create, it comes before the window's Exposes | 12 bytes |
| 7 | Resize requested | window, X, Y (signed), width, height: the rubber band's rectangle at release (at least the insets plus one client pixel each way); not sent when it is the window's own rectangle | 12 bytes |
| 8 | Frame button | window, button N (1 byte), inside (1 byte: 1 = released inside the zone; 1 at the press); flags bit 4 = pressed / released | 6 bytes |
| 9 | Focus changed | window (the new focus), previous window | 6 bytes |
| 10 | Screenshot chunk | length (1 byte, 0–240), then that many bytes of the FVB file; flags bit 6 = last chunk (see [Screenshot](#screenshot-0x03-start-0x04-next)) | 3–243 bytes |
| 11 | Frame shown | window, VSync count (16 bits): a swap of that window reached the screen at that VSync (see [Frame events](#frame-events-0x9d)) | 6 bytes |
| 12 | Aspect ratio changed | aspect (1 byte: 0 = 4:3, 1 = 16:9): the user changed it in the card's setup menu (see [Setup menu](#setup-menu-ctrlf12)) | 3 bytes |
| 13–254 | Reserved | | |

- Keyboard: physical key code in USB HID (1 byte), followed by the character translated by the card's configured layout, in UTF-8 (1 to 4 bytes; the first UTF-8 byte gives the length). Keys with no character (arrows, F1, etc.) send a single zero byte. A release carries the same character as its press (Shift let go first: 'A' pressed, 'A' released). Dead keys are composed on the card: the dead key sends zero, the next key's press carries the composed character (´ then a: á), see [input.md](modules/input.md#keyboard-layouts).
- Mouse button: button number (1 byte: 0 = left, 1 = right, 2 = middle, 3 = wheel up, 4 = wheel down), then X and Y of the click. The wheel sends one pressed event per notch and no release.
- Double click: flags bit 5 is set on a press of the left, right or middle button that comes within 400 ms (24 VSyncs) and 4 pixels (each way, on screen) of the previous press of the same button sent as a mouse-button event, on the same window and part. All presses and releases are sent as usual; only the second press is marked, and the press after it counts as a first again (a triple click reads as double, then single). Presses the card keeps (frame buttons, resizes, and the first press on a move zone) are never marked. Move zones (title bars) are the exception that lets a host see a double click there: a left press on a move zone counts as a first press (the card still keeps it and drags), unless that drag moved the window (even if it came back, or Esc sent it back); a left press on the same window's move zone within 400 ms and 4 pixels of it is not kept: it is sent as a mouse-button event on the frame part, in frame coordinates, marked, with no drag, and so are its release and any motion while it is held (to the grab, as usual). A move-zone press and a press sent as a mouse-button event never pair, either way. In graphics mode too (window 0); the wheel is never marked.
- Mouse motion: X and Y of the pointer, the mouse's own movement (relative X and Y, also where the pointer stops at the screen's edge) and 1 byte of pressed buttons (bit n = button n).
- Types 5–9 are sent only in GUI mode (tasks 17.2–17.10); see [GUI mode](#gui-mode).

#### Setup menu (Ctrl+F12)

In graphics and GUI mode (not in terminal mode, whose own setup menu has more items, nor in the demo), Ctrl+F12 opens a small setup menu on the card, drawn over the picture as a video overlay: the framebuffer is never touched and host commands keep running underneath (screenshots don't show it). It has two items, **Aspect ratio** (Auto / 4:3 / 16:9, as in the terminal's menu) and **Keyboard** (the layout). Up/Down pick an item, Left/Right change it, Esc, Enter or Ctrl+F12 close it.

- Ctrl+F12 never reaches the host in these modes (Ctrl, pressed and released, does). While the menu is open the host gets no keyboard or mouse events: every key press is the menu's, with its release; keys and buttons held when it opened still send their releases.
- The keyboard layout applies at once: later keyboard events carry characters from the new layout. No event says so.
- The aspect ratio applies when the menu closes. If it changed, the card sends event 12 with the new value: from 4:3 to 16:9 only the signal changes (4:3 resolutions now pillarboxed; the host may switch to codes 3–5); from 16:9 to 4:3 while a 16:9 resolution is shown, the card first switches, in the same mode, to the 4:3 resolution with the same rows (848x480 → 640x480, 848x240 → 640x240, 424x240 → 320x240), exactly as a mode switch (0x01) would: screen cleared, windows destroyed (GUI mode: a new root and its Expose), image and font slots emptied. On event 12 a host sends the info query to learn the mode and resolution, and redraws if they changed.
- Both choices are saved (the aspect ratio for the monitor shown on, as the terminal's menu does) and used at the next power-on. The host's 0x02 still overrides the aspect ratio, without an event.

### Framebuffer drawing

General rules:

- Coordinates are signed 16-bit (drawing partly off-screen is allowed; the card clips). Sizes (circle radius, rectangle width and height) are unsigned 16-bit; a width or height of 0 draws nothing, radius 0 draws one pixel.
- Filled flags: 0 = outline, any other value = filled.
- Colors are 1 byte (only the low 4 bits used today; ready for 8 bpp).
- Color is passed with each command.
- In version 1, all commands draw to the main framebuffer.

| Opcode | Command | Parameters |
| --- | --- | --- |
| 0x20 | Clear | color |
| 0x21 | Pixel | X, Y, color |
| 0x22 | Pixels, same color | count (16 bits), color, then X and Y of each pixel |
| 0x23 | Pixels, different colors | count (16 bits), then X, Y and color of each pixel |
| 0x24 | Line | start X, Y, end X, Y, color |
| 0x25 | Polyline / polygon | point count (16 bits), color, filled (1 byte), then X and Y of each point; if filled, the last point joins the first when not already joined; filled polygons take at most 256 points (more is an error, nothing drawn) |
| 0x26 | Circle | center X, Y, radius (16 bits), color, filled (1 byte) |
| 0x27 | Rectangle | corner X, Y, width, height (16 bits each), color, filled (1 byte) |
| 0x28 | Text | X, Y, font slot, foreground color, background color (255 = transparent, at every pixel format), text length (16 bits), UTF-8 text |
| 0x29 | Image | X, Y, image slot; draws the whole image |
| 0x2A | Advanced image | X, Y, image slot, options byte, optional sub-region (X, Y, width, height, 16 bits each) |
| 0x2B | Raw pixels | X, Y, width, height (16 bits each), then data at two pixels per byte, same as FVB format 0 |
| 0x2C | Swap buffers | none; swap happens at the next VSync, and the commands after it wait for that VSync. With a single buffer it only waits for the VSync. In GUI mode it only waits too (windows swap with 0x9C) and sends no "frame shown" |
| 0x2D | Show FPS | 1 byte (0 = off, other values = on) |

0x2E — Scroll: X offset and Y offset (signed 16 bits each; positive Y = up, negative Y = down; positive X = left, negative X = right), then background color for the exposed area. Performance: vertical scrolling is a single memory move and is the fastest; horizontal scrolling is slower because each row is moved separately; an odd X offset is slower still, because at 4 bpp every byte must be shifted by half a byte (figures in [performance.md](performance.md)). In graphics mode it moves the whole screen and ignores the clip rectangle (0x9A). In GUI mode it scrolls the target part, see [Scroll in GUI mode](#scroll-in-gui-mode-0x2e).

| Opcode | Command | Parameters |
| --- | --- | --- |
| 0x2F | Dotted line | start X, Y, end X, Y, color |
| 0x30 | Dotted rectangle | corner X, Y, width, height (16 bits each), color |
| 0x31 | Bevel rectangle | corner X, Y, width, height (16 bits each), top-left color, bottom-right color |

Dotted line (0x2F), horizontal or vertical only: draws the pixels between the endpoints (both included) whose varying coordinate is even, X along a row, Y along a column, in the target's coordinates (client or frame coordinates in GUI mode, screen coordinates in graphics mode), so neighbouring dotted lines line up whichever end they start at. A single point (both endpoints equal) counts as a row: drawn when its X is even. A slanted line draws nothing (logged).

Dotted rectangle (0x30), a focus ring: every other pixel of the border, counted from the corner rather than by parity: the top and bottom rows at X, X+2, ... up to X+width−1; the left and right columns at Y+2, Y+4, ... strictly between the top and bottom rows. Width or height 0 draws nothing; height 1 draws the top row only, width 1 one column.

Bevel rectangle (0x31): the top row and left column in the first color, the bottom row and right column in the second, drawn as four lines in that order (top, left, bottom, right), so the top-left corner has the first color and the other three corners the second. Width or height 0 draws nothing.

Advanced image options byte: bit 0 horizontal flip, bit 1 vertical flip, bits 2–3 rotation (0 = 0, 1 = 90, 2 = 180, 3 = 270 degrees clockwise), bit 4 use sub-region (off = whole image), bits 5–7 reserved (nonzero: the command is read but nothing is drawn). The sub-region's 8 bytes follow only when bit 4 is set. A sub-region is clipped to the image; one that misses the image draws nothing.

Order of operations: the sub-region is cut from the image first, then flipped, then rotated clockwise. X and Y are the top-left corner of the result. Both image commands honor the image's transparent color.

Raw pixels draw straight into the framebuffer without using a slot, for content shown once; upload is better for images drawn repeatedly. They have no transparent color: every pixel is drawn. Width or height 0 sends no data.

The text command always draws a single line: line breaks are not interpreted and there is no automatic wrapping. In graphics mode the font always comes from the slot given in the text command; the font chosen in the setup menu applies only to the terminal. X and Y are the top-left corner of the first character's cell; each character advances X by the font's width. The background fills the rest of each cell, or is left alone when it is 255; other values above 15 are masked to the low 4 bits like any color. Characters the font lacks, and malformed UTF-8 (one per bad sequence), draw the font's replacement character. An empty font slot draws nothing (the text bytes are still read).

Show FPS (0x2D): an overlay in the top-right corner, "NNN FPS" in the built-in 7x14 font, white on a black box, with the number of swaps (0x2C) carried out in the last second (updated every 60 VSyncs; a single-buffer 0x2C counts too, so a host that never sends 0x2C shows 0; at most 999 shown). Like the mouse pointer, it is drawn on top of the screen without touching the framebuffer. Off at start; it stays on across mode switches.

### Mouse pointer

- The pointer is shown by default whenever a mouse is connected (it appears and disappears with hot-plug).
- Special command 0xF2: show or hide the pointer (1 byte: 0 = hide, 1 = show). A hidden pointer stays hidden across hot-plug and switches between graphics modes until shown again; entering terminal mode shows it (it appears while a mouse is connected). Position is updated automatically by the card, which reads the mouse directly; the image is fixed.

### Special commands

- **Demo (0xF0)**: runs an on-screen demo that showcases the card and also serves as API documentation. Runs on the card itself, driven by the card's own keyboard and mouse. It opens on a landing page (what the card does) with a menu of sections: arrows and Enter, the item's number, or a mouse click open one; Tab switches the monitor's aspect ratio (see 0x02). Inside a section, Page Up / Page Down (or Left / Right) move between its pages, Esc goes back to the menu; a click on the left, middle or right third of the bottom line does the same. Sections: visual showcases (animations; color, text & images; 3D wireframe; a GUI), what the monitor says about itself (EDID), then the API reference, which opens on an index, by section, of the client-library functions, the events the card sends and the host connector's pinout (arrows and Enter, or a click, open one); each page shows one function (two short ones share a page): its C signature, what it does, its parameters, the bytes of an example call field by field, and the drawing it makes. Page Up / Page Down walk the pages in index order (column by column); Esc goes back to the index, and from there to the menu. The demo runs until the card is reset: there is no command or key to leave it. Every byte the host sends after 0xF0 (also later in the same transfer) is ignored, and the card sends no events: the event stream reads idle (0xFF) and the interrupt line stays off; events still queued at 0xF0 are dropped. On the Pico 2, GPIO10 held low at power-on starts the demo without a host (internal pull-up; leave it open for normal use).
- **No-op (0xFF)**: does nothing. Used on SPI when the host needs to read a response and has no command to send: it sends 0xFF repeatedly while reading the card's bytes.
- **Mouse pointer (0xF2)**: show or hide the pointer (1 byte: 0 = hide, 1 = show). Shown by default while a mouse is connected.
- **Ack / echo (0xF3)**: 1 byte chosen by the host; the card answers with the same byte through the event stream. Lets the host check whether the command stream is in sync; if the answer is missing or wrong, the host pulses the resync pin.
- **Defragment (0xF4)**: compacts uploaded images and fonts to merge free memory into one block. Possible because the host only refers to slots by number: the card moves the data and updates its slot table. The framebuffer is never moved (the video output reads it continuously). The busy pin stays high until it finishes. The host can compare available memory and largest free block in the info query to decide when to call it.

### GUI mode

Commands for GUI mode (mode 3), the window table the host's window manager drives. The behavior behind them (stacking, clipping, exposure, focus, zones, dragging) is in [gui.md](modules/gui.md). Implemented step by step in tasks 17.2–17.10 (0x99 with 17.9, 0x9A with 17.12; 0x9B–0x9D with tasks 13.8 and 13.9, protocol version 5): until a command is, it is skipped as an unknown opcode.

| Opcode | Command | Parameters |
| --- | --- | --- |
| 0x90 | Create window | id (16 bits), x, y (signed 16 bits; x = y = -32768: placed by the card), width, height (16 bits; both 0: default size), background color (255 = none), flags (1 byte), insets top, left, bottom, right (16 bits each) |
| 0x91 | Destroy window | id |
| 0x92 | Configure | id, x, y, width, height |
| 0x93 | Set focus | id (raises it too) |
| 0x94 | Set target | id, part (1 byte: 0 = client, 1 = frame) |
| 0x95 | Set insets | id, top, left, bottom, right (16 bits each) |
| 0x96 | Motion events | id, on (1 byte: 0 = off, other = on) |
| 0x97 | Define zone set | set (1 byte, 0–7), count (1 byte, up to 16), then each zone: x1, y1, x2, y2 (signed 16 bits), action (1 byte) |
| 0x98 | Window zone set | id, set (1 byte; 255 = none) |
| 0x99 | Set background | id, color (1 byte; 255 = none) |
| 0x9A | Set clip | x, y (signed 16 bits), width, height (16 bits), in the target part's coordinates |
| 0x9B | Double buffer | id, on (1 byte: 0 = off, other = on) |
| 0x9C | Swap window | id |
| 0x9D | Frame events | id, on (1 byte: 0 = off, other = on); in graphics mode window 0 only |

- Window ids are 16 bits, chosen by the host; 0 is the root, created on entering GUI mode.
- Outside GUI mode, all of them except 0x96, 0x9A and 0x9D are read, dropped and logged; 0x96 and 0x9D work in graphics mode for window 0 only (another id is dropped and logged), 0x9A clips the screen (see Set clip). In terminal mode all are dropped, as with other commands.
- Create flags: bit 0 popup, bit 1 motion events, bit 2 always on top (reserved for a later version: must be 0), bits 3–7 reserved. A reserved bit set drops the create (logged).
- Create is dropped when: the id is 0 or in use, the table is full, only one of width and height is 0, a popup has insets.
- Set focus raises the window (popups stay above normal windows) and sends "focus changed" when the focus moves, before the Exposes of what the raise uncovered. Window 0 can be focused. Dropped for an unknown id. A mouse press also raises and focuses the window under the pointer, except a popup, which is only raised.
- Configure is always the geometry given: x = y = -32768 is an ordinary position and no "configured" event comes back. It is dropped when the id is 0 or unknown, or width or height is 0. The same geometry again changes nothing.
- Zone actions: 1 = move (a double click there is sent instead, see [Events](#events)); resize 2 = top, 3 = bottom, 4 = left, 5 = right, 6 = top-left, 7 = top-right, 8 = bottom-left, 9 = bottom-right; 0x80 + N = button N (0–127); others reserved (the zone set is dropped).
- Entering GUI mode empties every zone set. Window zone set (0x98) is dropped for the root and popups.
- Set background: the color the card fills the window's newly visible areas with from then on (both parts), as the create's background does; 255 = none (not filled). Nothing is filled or exposed at once: the window manager paints the window if the change should show now. Works on the root too, whose background is black on entering GUI mode (a desktop color there hides the moment between the card's fill and the window manager's repaint). Dropped for an unknown id. The same color again changes nothing.
- Set clip: from then on, 0x20–0x2B and 0x2F–0x31 into the target draw only inside the intersection of this rectangle and the part's visible area, cut at the pixel (half a glyph, an image's or raw pixels' edge); 0x20 clear fills only that intersection. Width or height 0: nothing is drawn until the clip changes. The rectangle is in the part's coordinates, so it moves with its window and is kept across window changes. Set target (0x94) always clears it, also onto the same target (that is how the host clears it: a window manager interleaving its clients' drawing behind its own set targets never leaks one client's clip into another's drawing); so do destroying the target window and any mode switch. Exposes, the card's background fills, hit-testing and the window table ignore it. Dropped (logged) when there is no target. In graphics mode (single or double buffer) the screen is window 0's client area: the rectangle clips 0x20–0x2B and 0x2F–0x31 on the screen until the next mode switch; 0x2E scroll ignores it.
- Drawing commands in GUI mode: 0x20–0x2B and 0x2F–0x31 draw into the target part (0x20 clear fills the part's visible area, within the clip rectangle if one is set); into a double-buffered window's client area they draw into its back buffer (see below). 0x2C waits for the VSync, as with a single buffer. 0x2D works as before. 0x2E scrolls the target part (see below).

#### Window double buffer (0x9B, 0x9C)

For games and animations in a window: the client area is drawn off screen and shown at a VSync, with no flicker or tearing, and the card repaints it by itself when it shows again.

- **0x9B on** gives the window two buffers the size of its client area: a back buffer (drawn into) and a front buffer (what the screen shows of the client area). Any window can have them, the root and popups too. The frame is never buffered: drawing into it (set target, frame part) goes to the screen as before.
- **Memory:** 2 × ((w + 1) / 2) × h bytes for a w × h client area, as two blocks of half that, taken from the image and font memory (the info query's available memory and largest free block; each block must fit in a free gap: 0xF4 defragment helps, and may move them). 320 × 240: 2 × 38400 bytes. When they don't fit, 0x9B is rejected and logged and the window stays single-buffered, as uploads are: the host checks the info query first. A mode switch, destroying the window or 0x9B off frees them.
- **Turning it on:** the screen doesn't change: both buffers get what the client area shows (parts covered by other windows or off the screen: the window's background, black for none). The card then sends one Expose of the whole client area (client part, 0, 0, width, height, count 0), so the host draws a complete first frame and swaps it in. 0x9B on again, or off again, changes nothing (logged).
- **Drawing:** with the window's client area as the target (0x94), 0x20–0x2B, 0x2E and 0x2F–0x31 draw into the back buffer, in client coordinates, clipped to the client area and to the clip rectangle (0x9A) if one is set, whatever covers the window on screen (the back buffer is all drawable). 0x20 clear fills the whole back buffer (within the clip rectangle). Set target clears the clip rectangle as usual.
- **0x9C swap window (id):** at the next VSync the back and front buffers trade places and the card copies the new front buffer to what the client area shows, top rows first, starting in the vertical blanking, so the copy stays ahead of the video and nothing tears (320 × 240: 0.36 ms at an even screen x, 1.8 ms at an odd x, see [performance.md](performance.md); put game windows' client areas at an even x). The commands after it wait for that VSync, as after 0x2C. The new back buffer holds the frame before last (not cleared), as with 0x2C. A window without buffers only waits for the VSync (and sends "frame shown" if asked). Each 0x9C waits for a VSync of its own: two windows swapped one after the other show on two consecutive VSyncs. Dropped and logged, with no wait, for an unknown id or outside GUI mode.
- **Exposes:** the card repaints a double-buffered client area from its front buffer whenever it shows again (another window moves off it or is destroyed, a raise, a move of the window itself, coming back from off the screen, the card dragging it): no Expose is sent for it. The frame gets its Exposes as usual. The exception: whenever the buffers are made (0x9B on, and a configure or insets change that changes the client area's size), one Expose of the whole client area.
- **Resize:** a configure (0x92) or set insets (0x95) that changes the client area's size frees both buffers and makes new ones at the new size, filled with the window's background (black for none); the client area shows that until the next swap, and one whole-client Expose goes out. If the new buffers don't fit, the window becomes single-buffered (logged) and gets its Exposes like any window (see [CORNER_CASES.md](CORNER_CASES.md)); the host sees it in the info query's memory, and should turn double buffering back on when it fits. A move, or insets that keep the client size, keep the buffers.
- **Off:** the buffers are freed; the screen keeps what it shows; from then on drawing goes to the screen and covered parts are exposed as usual.

#### Frame events (0x9D)

- **0x9D (id, on)** turns "frame shown" events on or off for a window; off when it is created. In graphics mode (single or double buffer) only window 0, the screen: it lasts across mode switches, like 0x96's; another id is dropped and logged. In GUI mode any window; an unknown id is dropped and logged.
- **Frame shown** (event type 11): type, flags (0), window (16 bits), VSync count (16 bits). Sent after each 0x2C in graphics mode (window 0, single buffer too, where 0x2C only waits) and after each 0x9C of that window in GUI mode, once the VSync it waited for has passed and the frame is on screen (after the window's copy). 0x2C in GUI mode sends none.
- **VSync count:** the card's count of VSyncs since power-on, low 16 bits, of the VSync at which the frame went on screen. Two frames one apart: none missed; two apart: the frame came a VSync late (the host was late, or the card was still drawing). It wraps after about 18 minutes at 60 Hz: compare with 16-bit arithmetic.
- **Pacing:** a host keeps one frame waiting on the card: it sends frame N + 1 (drawing, then its swap) right after frame N's swap, and frame N + 2 when "frame shown" for N comes. The card draws N + 1 as soon as N is on screen, so a frame is ready at every VSync with no echo (0xF3) round trip. At the advertised 1.2 MHz, a frame is at most about 2500 bytes of commands (see [performance.md](performance.md)).
- An ordinary event: it goes when the window is destroyed, and can be dropped (the oldest first) when the queue is full.

#### Scroll in GUI mode (0x2E)

- Scrolls the target part (client or frame) within the clip rectangle (0x9A), with graphics mode's signs (positive dx moves the contents left, positive dy up). The area is the part, cut by the clip rectangle if one is set; nothing outside it changes. Dropped and logged with no target; does nothing when the target part shows nothing (covered, or empty).
- **On screen** (a single-buffered window, or any frame): a pixel takes the one dx to its right and dy below it when both show; otherwise it gets the color. Pixels whose source lies outside the area (the strip scrolled in) are only filled: the host knows them. Pixels whose source lies inside the area but didn't show (under another window, off the screen) are filled and reported as Exposes of that part (in part coordinates, up to 4 rectangles, else one around them, count as usual), after the scroll. Pixels that don't show are not touched.
- **Double-buffered client area:** the back buffer scrolls, all of it known, so no Exposes; the screen changes at the next 0x9C.

### Version 2

- **Surfaces** (0x80–0x8F): select surface, create surfaces, copy rectangles between surfaces honoring the transparent color, and surface composition.
- **3D wireframe** (0x60–0x7F): the host uploads a model (vertices and edges) to a slot, then sends only rotation, position and camera; the card computes and draws, using fixed point on microcontrollers without an FPU.
