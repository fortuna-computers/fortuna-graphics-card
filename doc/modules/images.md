# Images module (final)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [tasks](../tasks.md) section 8.

- Separate module that uses the framebuffer.
- The card accepts only the FVB format (uncompressed or RLE, 4 bpp).
- Conversion from PNG, JPG or BMP and dithering to 16 colors are done on the PC by the image converter, not on the card.
- RLE images are decompressed on upload and stored uncompressed, so drawing is fast.
- Uploading to an occupied slot replaces the old image and frees its memory.
- Drawing from an empty slot does nothing (same for text with an empty font slot).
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
