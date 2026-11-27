# Fonts module (final)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [tasks](../tasks.md) section 7.

- A font is a 1-bit-per-pixel image; colors are applied at draw time (foreground, background or transparent background).
- Fixed-width fonts only for now.
- About four fonts built into the firmware, selectable in terminal mode. Font slots 0–15 are reserved for built-in fonts (room to add more later); fonts uploaded by the host use slot 16 and up (FVF format).
- Initial built-in font sizes (may change later): 4x6 (compact, fits more text), 7x14 (a font drawn by Andre; the terminal default — at 640x480 it gives 91 columns by 34 rows), 8x16 (standard).
- Character coverage of the 7x14 font: ASCII, Latin characters (accents) and some graphic characters (e.g. box drawing), matching the terminal's UTF-8 subset. Other built-in fonts may cover fewer characters (e.g. the 4x6 font only ASCII); missing characters show the font's replacement character, defined in its FVF header.

## Font format — FVF

- Separate format from FVB but in the same family: own 2-byte magic, 1-byte version, little-endian values.
- 1 bit per pixel (8 pixels per byte); fixed width, same for all characters.
- The file stores the font as a character sheet (an image), side by side over several rows, which makes conversion from PNG easy. On load, the card or emulator slices and stores characters individually (each character starting on a new byte, with padding at the end of each row, for performance).
- The default font lives in flash, already sliced.
- No compression: an 8x16 font with 512 characters takes about 8 KB.

Header:

| Field | Size | Description |
| --- | --- | --- |
| Magic | 2 bytes | Letters "FF" |
| Version | 1 byte | Format version |
| Format | 1 byte | 0 = uncompressed, others reserved for future compression |
| Character width | 1 byte | In pixels |
| Character height | 1 byte | In pixels |
| Characters per sheet row | 16 bits | Number of columns in the sheet |
| Range count | 1 byte | Number of Unicode ranges |
| Replacement character | 32 bits | Unicode code point drawn when a character is not in the font |

Range table (one entry per range, e.g. A–Z, a–z, 0–9, a Unicode block):

| Field | Size |
| --- | --- |
| First Unicode code point | 32 bits |
| Character count | 16 bits |

Characters appear in the sheet in order, range by range.

## Font converter input (PC)

- A PNG with the character sheet, plus a UTF-8 JSON file describing the font.
- The JSON gives the character size (width and height) and the list of ranges, each with a first and last character.
- Characters can be written directly (e.g. "A" to "Z") or as Unicode code points (e.g. "U+0020") for ones that can't be typed or seen.
- Characters per sheet row are computed from the image width.
- The JSON also names the replacement character, written directly or as a U+ code point, like the ranges.

## Related

- SPI upload and text commands: [protocol.md § Upload](../protocol.md#upload), [§ Framebuffer drawing](../protocol.md#framebuffer-drawing)
- Font converter: [overview.md § Support tools](../overview.md#support-tools-pc)
