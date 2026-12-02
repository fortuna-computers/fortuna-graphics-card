# SPI protocol and command reference

Part of the Fortuna requirements; see [overview](overview.md). This is the interface between host and card: changes need Andre's approval.

## General rules

- Bytecode based: one byte identifies the command, and each command has its own parameter format.
- No generic length field: variable-length commands already state their own size (text length, number of points or pixels, file size, width and height). Version compatibility is checked via the protocol version in the info query.
- Most commands have no response. The card only sends data to the host for info responses and events.
- Every ready response asserts the interrupt pin.
- Multi-byte values are little endian.

## Command groups

### Opcode ranges

| Range | Group |
| --- | --- |
| 0x00–0x0F | Info and initialization |
| 0x10–0x1F | Upload |
| 0x20–0x5F | Framebuffer drawing (0x40 opcodes) |
| 0x60–0x7F | 3D graphics (0x20 opcodes, version 2) |
| 0x80–0x8F | Surfaces (version 2) |
| 0x90–0xEF | Reserved |
| 0xF0–0xFF | Special commands |

### Info (0x00)

Query command. The response is not sent directly: it goes into the event queue as an info event (type 3), followed by these 19 bytes, and reaches the host through the event stream like any other event:

| Field | Size | Description |
| --- | --- | --- |
| Protocol version | 1 byte | Command language version |
| Current mode and resolution | 1 byte | Same format as the mode-switch byte |
| Total memory | 32 bits | Total RAM, in bytes (520 KB on the Pico 2) |
| Available memory | 32 bits | Total free memory, in bytes |
| Largest free block | 32 bits | Largest contiguous free block, in bytes; the biggest upload that fits |
| Resolution capabilities | 16 bits | Low byte = resolutions supported with single buffer; high byte = resolutions supported with double buffer. Same bit order in both (bit r = resolution code r of the mode-switch byte: bits 0–2 = the 4:3 resolutions, bits 3–5 = the 16:9 ones, reported only while the monitor is set to 16:9 (0x02); other bits reserved, up to 8 resolutions) |
| Device capabilities | 1 byte | Bit 0 = keyboard connected, bit 1 = mouse connected, bits 2–4 = output type (0 = VGA, 1 = DVI, 2 = emulator, others reserved), bits 5–7 reserved |
| Maximum SPI clock | 16 bits | In kHz (1200 on the Pico 2: drawing keeps up with the link up to about 1.7 MHz without a busy pin; slower chips report less) |

### Initialization (0x01 — mode switch)

One parameter byte:

- Upper 4 bits (mode): 0 = terminal, 1 = graphics with single buffer, 2 = graphics with double buffer, others reserved. Double buffering doubles framebuffer memory (e.g. about 76 KB at 320x240); the card rejects it if memory is insufficient.
- Lower 4 bits (resolution): 0 = 640x480, 1 = 640x240, 2 = 320x240 (4:3); 3 = 848x480, 4 = 848x240, 5 = 424x240 (16:9); others reserved. Codes 3–5 need the monitor set to 16:9 (0x02); otherwise the switch is rejected like any resolution the output cannot show. On a 16:9 monitor, codes 0–2 are shown pillarboxed: the 4:3 picture centered on an 848x480 signal with 104 black pixels on each side; the framebuffer and its memory are the same as on a 4:3 monitor. When the host switches to terminal mode, the resolution bits are ignored: the terminal always uses the resolution saved in the setup menu.
- The switch clears the screen. A rejected switch (reserved values, not enough memory) is logged and leaves the card in its previous mode; the host sees the mode in the info query.
- In terminal mode the card runs only info (0x00), mode switch (0x01), aspect ratio (0x02), demo (0xF0), echo (0xF3) and no-op (0xFF). Every other command is read in full, so the stream stays in sync, then dropped and logged; no event is sent. Keyboard and mouse go to the terminal, so no keyboard or mouse events are sent either.

### Monitor aspect ratio (0x02)

One parameter byte: 0 = 4:3, 1 = 16:9. Other values are rejected and logged.

- Tells the card the shape of the monitor. On 4:3 the card sends a 640x480 signal and offers resolutions 0–2; on 16:9 it sends an 848x480 signal and offers 0–5, with 0–2 pillarboxed (see the mode switch).
- Lasts until reboot. At power-on the card uses the setup menu's choice ("Aspect ratio") saved for that monitor, known by its EDID maker and product codes (task 14.5); Auto, the monitor's shape from its EDID (task 14.2), when it has none; and the value saved for monitors without EDID when the monitor doesn't answer. On the demo's menu, Tab switches between 4:3 and 16:9 the same way, until reboot. The host command always overrides it, since some monitors, switches and adapters report a wrong EDID. The command never saves the value.
- Takes effect at once, in graphics and terminal mode. While a 4:3 resolution is shown, only the signal changes (pillar bars on or off); the framebuffer, its contents and the slots stay as they are. While a 16:9 resolution is shown, 4:3 is rejected and logged: the host switches to a 4:3 resolution first.
- The info query shows the result in the resolution capabilities (bits 3–5).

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
- Mouse-motion events are disabled by default; they are turned on or off with special command 0xF1.

Event format:

- First byte: bits 7..5 type (0 = keyboard, 1 = mouse button, 2 = mouse motion, 3 = info response, 4 = echo response, 5–6 reserved, 7 never used), bit 4 pressed (1) / released (0), bits 3..0 modifiers (bit 0 Shift, bit 1 Ctrl, bit 2 Alt, bit 3 Super). An info response therefore starts with 0x60. Because type 7 is never used, an event's first byte can never be 0xFF. Modifiers apply to all event types.
- Echo response: 1 byte, the same byte the host sent with 0xF3.
- Keyboard: physical key code in USB HID (1 byte), followed by the character translated by the card's configured layout, in UTF-8 (1 to 4 bytes; the first UTF-8 byte gives the length). Keys with no character (arrows, F1, etc.) send a single zero byte. A release carries the same character as its press (Shift let go first: 'A' pressed, 'A' released). Dead keys are composed on the card: the dead key sends zero, the next key's press carries the composed character (´ then a: á), see [input.md](modules/input.md#keyboard-layouts).
- Mouse button: button number (1 byte: 0 = left, 1 = right, 2 = middle, 3 = wheel up, 4 = wheel down), then X and Y of the click (16 bits each). The wheel sends one pressed event per notch and no release.
- Mouse motion: absolute X and Y (16 bits each), relative X and Y (signed 16 bits each) and 1 byte of pressed buttons.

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
| 0x2C | Swap buffers | none; swap happens at the next VSync, and the commands after it wait for that VSync. With a single buffer it only waits for the VSync |
| 0x2D | Show FPS | 1 byte (0 = off, other values = on) |

0x2E — Scroll: X offset and Y offset (signed 16 bits each; positive Y = up, negative Y = down; positive X = left, negative X = right), then background color for the exposed area. Performance: vertical scrolling is a single memory move and is the fastest; horizontal scrolling is slower because each row is moved separately; an odd X offset is slower still, because at 4 bpp every byte must be shifted by half a byte.

Advanced image options byte: bit 0 horizontal flip, bit 1 vertical flip, bits 2–3 rotation (0 = 0, 1 = 90, 2 = 180, 3 = 270 degrees clockwise), bit 4 use sub-region (off = whole image), bits 5–7 reserved (nonzero: the command is read but nothing is drawn). The sub-region's 8 bytes follow only when bit 4 is set. A sub-region is clipped to the image; one that misses the image draws nothing.

Order of operations: the sub-region is cut from the image first, then flipped, then rotated clockwise. X and Y are the top-left corner of the result. Both image commands honor the image's transparent color.

Raw pixels draw straight into the framebuffer without using a slot, for content shown once; upload is better for images drawn repeatedly. They have no transparent color: every pixel is drawn. Width or height 0 sends no data.

The text command always draws a single line: line breaks are not interpreted and there is no automatic wrapping. In graphics mode the font always comes from the slot given in the text command; the font chosen in the setup menu applies only to the terminal. X and Y are the top-left corner of the first character's cell; each character advances X by the font's width. The background fills the rest of each cell, or is left alone when it is 255; other values above 15 are masked to the low 4 bits like any color. Characters the font lacks, and malformed UTF-8 (one per bad sequence), draw the font's replacement character. An empty font slot draws nothing (the text bytes are still read).

Show FPS (0x2D): an overlay in the top-right corner, "NNN FPS" in the built-in 7x14 font, white on a black box, with the number of swaps (0x2C) carried out in the last second (updated every 60 VSyncs; a single-buffer 0x2C counts too, so a host that never sends 0x2C shows 0; at most 999 shown). Like the mouse pointer, it is drawn on top of the screen without touching the framebuffer. Off at start; it stays on across mode switches.

### Mouse pointer

- The pointer is shown by default whenever a mouse is connected (it appears and disappears with hot-plug).
- Special command 0xF2: show or hide the pointer (1 byte: 0 = hide, 1 = show). A hidden pointer stays hidden across hot-plug and switches between graphics modes until shown again; entering terminal mode shows it (it appears while a mouse is connected). Position is updated automatically by the card, which reads the mouse directly; the image is fixed.

### Special commands

- **Demo (0xF0)**: runs an on-screen demo that showcases the card and also serves as API documentation. Runs on the card itself, driven by the card's own keyboard and mouse. It opens on a landing page (what the card does) with a menu of sections: arrows and Enter, the item's number, or a mouse click open one; Tab switches the monitor's aspect ratio (see 0x02). Inside a section, Page Up / Page Down (or Left / Right) move between its pages, Esc goes back to the menu; a click on the left, middle or right third of the bottom line does the same. Sections: visual showcases (animations; color, text & images; 3D wireframe; a GUI), what the monitor says about itself (EDID), then the API reference, which opens on an index, by section, of the client-library functions, the events the card sends and the host connector's pinout (arrows and Enter, or a click, open one); each page shows one function (two short ones share a page): its C signature, what it does, its parameters, the bytes of an example call field by field, and the drawing it makes. Page Up / Page Down walk the pages in index order (column by column); Esc goes back to the index, and from there to the menu. The demo runs until the card is reset: there is no command or key to leave it. Every byte the host sends after 0xF0 (also later in the same transfer) is ignored, and the card sends no keyboard or mouse events. On the Pico 2, GPIO10 held low at power-on starts the demo without a host (internal pull-up; leave it open for normal use).
- **No-op (0xFF)**: does nothing. Used on SPI when the host needs to read a response and has no command to send: it sends 0xFF repeatedly while reading the card's bytes.
- **Mouse-motion events (0xF1)**: enable or disable mouse-motion events (1 byte: 0 = off, 1 = on). Off by default.
- **Mouse pointer (0xF2)**: show or hide the pointer (1 byte: 0 = hide, 1 = show). Shown by default while a mouse is connected.
- **Ack / echo (0xF3)**: 1 byte chosen by the host; the card answers with the same byte through the event stream. Lets the host check whether the command stream is in sync; if the answer is missing or wrong, the host pulses the resync pin.
- **Defragment (0xF4)**: compacts uploaded images and fonts to merge free memory into one block. Possible because the host only refers to slots by number: the card moves the data and updates its slot table. The framebuffer is never moved (the video output reads it continuously). The busy pin stays high until it finishes. The host can compare available memory and largest free block in the info query to decide when to call it.

### Version 2

- **Surfaces** (0x80–0x8F): select surface, create surfaces, copy rectangles between surfaces honoring the transparent color, and surface composition.
- **3D wireframe** (0x60–0x7F): the host uploads a model (vertices and edges) to a slot, then sends only rotation, position and camera; the card computes and draws, using fixed point on microcontrollers without an FPU.
