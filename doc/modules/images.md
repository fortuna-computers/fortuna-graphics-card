# Images module (final)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [done](../tasks-done.md) section 8.

- Separate module that uses the framebuffer.
- The card accepts only the FVB format (uncompressed or RLE, 4 bpp).
- Conversion from PNG, JPG or BMP and dithering to 16 colors are done on the PC by the image converter, not on the card.
- RLE images are decompressed on upload and stored uncompressed, so drawing is fast.
- Image slots 0–1023 (`IMAGE_SLOTS`). Uploading to an occupied slot is rejected (logged; the old image stays): the host deletes the slot first.
- Drawing from an empty slot does nothing (same for text with an empty font slot).
- A bad upload (header, size, RLE data) or one that does not fit is drained, logged, and leaves the slot empty. A mode switch empties every slot.
- Code: `src/images/images.{h,c}`: `images_upload_begin/data/end` (streamed by the dispatcher, so files larger than the receive queue go through), `images_delete`, `images_delete_all`, `images_draw`, `images_draw_ex` (`ImageOptions`). Each image lives in one slot-memory block (`framebuffer/slot_memory.h`) owned by its slot entry; rows are drawn with `fb_draw_packed`, which copies whole bytes when nothing is transparent and the nibbles line up. Flips and rotations go pixel by pixel, over the on-screen part only.
- Screenshots (0x03, 0x04, [protocol.md § Screenshot](../protocol.md#screenshot-0x03-start-0x04-next)) send the screen back as an FVB file, encoded row by row from the framebuffer as the chunks go out (`src/comm/screenshot.c`; RLE when its size, counted at the start, beats raw). `fvb_decode` (`fvb.h`) turns FVB data back into pixels, for `fvb-convert --to-png` and the tests.
- Image commands (0x29, 0x2A) honor the transparent color from the FVB header: pixels of that color are not drawn. Images with no transparency (255) are copied directly.

## Image format — FVB (Fortuna VGA Bitmap)

Header (9 bytes, little endian):

| Field | Size | Description |
| --- | --- | --- |
| Magic | 2 bytes | Letters "FB" |
| Version | 1 byte | Format version |
| Width | 16 bits | In pixels |
| Height | 16 bits | In pixels |
| Transparent color | 1 byte | 0–15 = color index; 255 = no transparency |
| Format | 1 byte | 0 = uncompressed, 1 = RLE, others reserved |

Data:

- **Format 0 (uncompressed)**: two pixels per byte, first pixel in the upper 4 bits. With odd width, each row ends with a zero-padded half byte.
- **Format 1 (RLE)**: each byte has 4 bits of count (1 to 16 pixels) and 4 bits of color: upper 4 bits = count − 1 (0–15 means 1–16 pixels), lower 4 bits = color. Each row starts a new run; no run crosses into the next row.

## Related

- SPI upload and image commands: [protocol.md § Upload](../protocol.md#upload), [§ Framebuffer drawing](../protocol.md#framebuffer-drawing)
- Image converter: [overview.md § Support tools](../overview.md#support-tools-pc)
