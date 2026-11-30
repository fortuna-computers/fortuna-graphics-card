# Fonts module (final)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [tasks](../tasks.md) section 7.

- A font is a 1-bit-per-pixel image; colors are applied at draw time (foreground, background or transparent background).
- Fixed-width fonts only for now.
- Fonts built into the firmware, selectable in terminal mode, in font slots 0–7 (room to add more later); fonts uploaded by the host use slots 8–15 (FVF format). Built in now: 0 fortuna 7x14 (drawn by Andre; the terminal default — at 640x480 it gives 91 columns by 34 rows), 1 toshiba 8x15, 2 vga 8x16, 3 ibm 8x16, all 256 characters of a CP437 sheet mapped to Unicode (`data/fonts/`); 4 tiny5 6x9 ([Tiny5 Mono](https://github.com/Gissio/font_Tiny5Mono) by Stefan Schmidt, SIL OFL 1.1, license in `data/fonts/tiny5-OFL.txt`): plain CP437, then the 126 characters of `data/fonts/extra-chars.md` outside CP437, then ã õ Ã Õ (386 characters; 106x53 cells at 640x480). Its sheet is drawn from the font's BDF by `tools/bdf-sheet/bdf-sheet.py` (Python + Pillow, development only); accented capitals, one row taller than the 7-pixel ascent, lose the gap between accent and letter.
- Character coverage of the 7x14 font: ASCII, Latin characters (accents) and some graphic characters (e.g. box drawing), matching the terminal's UTF-8 subset. Other built-in fonts may cover fewer characters (e.g. the 4x6 font only ASCII); missing characters show the font's replacement character, defined in its FVF header.

## Font format — FVF

- Separate format from FVB but in the same family: own 2-byte magic, 1-byte version, little-endian values.
- 1 bit per pixel (8 pixels per byte); fixed width, same for all characters.
- The file stores the font as a character sheet (an image), side by side over several rows, which makes conversion from PNG easy. On load, the card or emulator slices and stores characters individually (each character starting on a new byte, with padding at the end of each row, for performance).
- The built-in fonts live in flash, already sliced: `make fonts` runs `fvf-convert --c NAME` on each sheet in `data/fonts/` and writes `src/fonts/builtin/NAME.c` (checked in, so the Pico build needs no PC tool). `tests/test_fonts` converts the sheets again and fails if a generated file is out of date.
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

Sheet (after the range table): 1 bit per pixel, 1 = ink, leftmost pixel in bit 7. The sheet is (characters per row × width) pixels wide and (rows × height) tall, rows = ⌈characters / characters per row⌉; each pixel row starts on a new byte. Cells after the last character are 0. Shared code: `src/fonts/fvf.{h,c}`.

## In-memory format and code

- `src/fonts/font.h`: a `Font` holds width, height, bytes per glyph row (⌈width / 8⌉), the glyphs one after another (each pixel row on its own byte(s), leftmost pixel in bit 7) and the ranges sorted by first code point, each with the index of its first glyph (the sheet keeps the FVF range order). `font_glyph` finds a character by binary search and falls back to the replacement glyph. `font_draw_char` / `font_draw_text` draw into a framebuffer (`text.c`; background > 15 = transparent).
- `src/fonts/utf8.h`: streaming UTF-8 decoder (the text command's bytes may arrive in pieces); malformed input gives `UTF8_INVALID`, which draws as the replacement.
- `src/fonts/fonts.h`: the slot table, `fonts_get(slot)`, upload (`fonts_upload_begin/data/end`: the sheet is sliced into glyphs as it streams in, so a file larger than the receive queue goes through), `fonts_delete`, `fonts_delete_all` (mode switch). An uploaded font takes two slot-memory blocks (ranges, glyphs). A rejected upload (built-in or occupied slot, bad header, overlapping ranges, replacement in no range, size not matching the header, more than 65535 characters, no memory) is drained and logged; the slot stays as it was.
- Font data and lookup (`fvf.c`, `font.c`, `utf8.c`, the built-ins) have no framebuffer dependency, so the framebuffer's FPS overlay can draw with the 7x14 font.

## Font converter input (PC)

`fvf-convert SHEET.png FONT.txt OUTPUT.fvf` (`tools/fvf-convert/`); `fvf-convert --c NAME SHEET.png FONT.txt OUTPUT.c` writes a built-in font's C source instead.

- A PNG with the character sheet: opaque pixels (alpha ≥ 128) are ink, transparent pixels are background; the color doesn't matter. A sheet with no transparent pixels at all (e.g. white on black) is read by brightness instead: light pixels (luma ≥ 128) are ink, dark ones background; one where every pixel is opaque and light is an error. Its width must be a multiple of the character width (characters per sheet row = width / character width), its height a multiple of the character height, with enough rows for all characters. Ink after the last character is dropped with a warning.
- A UTF-8 text file describing the font, one statement per line, `#` starts a comment line:

```
# 7x14 terminal font
size 7x14
replacement ?
range U+0020 U+007E
range U+00A0 U+00FF
range U+2500 U+257F
```

- A character is written directly (one UTF-8 character) or as `U+` and 4–6 hex digits (needed for a space). `size`, `replacement` and at least one `range` are required; ranges must not overlap and the replacement must be in one of them. Errors name the line.

## Related

- SPI upload and text commands: [protocol.md § Upload](../protocol.md#upload), [§ Framebuffer drawing](../protocol.md#framebuffer-drawing)
- Font converter: [overview.md § Support tools](../overview.md#support-tools-pc)
