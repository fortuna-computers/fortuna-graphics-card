#!/usr/bin/env python3
"""Draws a font character sheet (PNG) for fvf-convert from a BDF bitmap font.

    bdf-sheet.py FONT.bdf FONT.txt SHEET.png

FONT.txt is the fvf-convert description (size, ranges): the sheet gets its
characters in range order, 32 per row, white ink on black. Each glyph sits on
the BDF baseline (FONT_ASCENT pixels below the cell top). A glyph that rises k rows
above the cell (accented capitals in a small font) has the k rows just above
its cap height ORed into the cap's top row, so the accent sits on the letter.
Fails on a character missing from the BDF, an advance that doesn't match the
cell width, or ink that still falls outside the cell. Development only (needs Pillow); the sheet is checked in.
"""
import sys
from PIL import Image

COLUMNS = 32


def read_bdf(path):
    """Returns (ascent, cap height, {code point: (dwidth, w, h, xoff, yoff, rows)})."""
    glyphs, ascent, cap, cur, rows = {}, None, None, None, None
    for line in open(path, encoding="utf-8"):
        f = line.split()
        if not f:
            continue
        if f[0] == "FONT_ASCENT":
            ascent = int(f[1])
        elif f[0] == "CAP_HEIGHT":
            cap = int(f[1])
        elif f[0] == "STARTCHAR":
            cur = {}
        elif f[0] == "ENCODING":
            cur["cp"] = int(f[1])
        elif f[0] == "DWIDTH":
            cur["dwidth"] = int(f[1])
        elif f[0] == "BBX":
            cur["bbx"] = tuple(int(x) for x in f[1:5])
        elif f[0] == "BITMAP":
            rows = []
        elif f[0] == "ENDCHAR":
            w, h, xo, yo = cur["bbx"]
            glyphs[cur["cp"]] = (cur["dwidth"], w, h, xo, yo, rows)
            cur, rows = None, None
        elif rows is not None:
            rows.append(int(f[0], 16) << (32 - len(f[0]) * 4))   # leftmost pixel in bit 31
    if ascent is None or cap is None:
        sys.exit(f"{path}: needs FONT_ASCENT and CAP_HEIGHT")
    return ascent, cap, glyphs


def fit_accent(glyph, ascent, cap):
    """Folds the rows between accent and cap into the cap (see the docstring)."""
    dwidth, w, h, xo, yo, rows = glyph
    over = yo + h - ascent
    if over <= 0 or yo + h - cap <= over:
        return glyph
    rows = list(rows)
    top = yo + h - cap               # index of the cap's top row
    for _ in range(over):
        rows[top] |= rows[top - 1]
        del rows[top - 1]
        top -= 1
    return dwidth, w, h - over, xo, yo, rows


def read_description(path):
    """Returns ((width, height), [code points in sheet order])."""
    size, cps = None, []
    for n, line in enumerate(open(path, encoding="utf-8"), 1):
        f = line.split()
        if not f or f[0].startswith("#"):
            continue
        if f[0] == "size":
            size = tuple(int(x) for x in f[1].split("x"))
        elif f[0] == "range":
            a, b = (int(x[2:], 16) for x in f[1:3])
            cps.extend(range(a, b + 1))
    if size is None or not cps:
        sys.exit(f"{path}: needs a size and at least one range")
    return size, cps


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__.strip().splitlines()[2].strip())
    bdf_path, txt_path, png_path = sys.argv[1:]
    ascent, cap, glyphs = read_bdf(bdf_path)
    (cw, ch), cps = read_description(txt_path)
    rows = (len(cps) + COLUMNS - 1) // COLUMNS
    sheet = Image.new("P", (COLUMNS * cw, rows * ch), 0)
    sheet.putpalette([0, 0, 0, 255, 255, 255])
    errors = []
    for i, cp in enumerate(cps):
        if cp not in glyphs:
            errors.append(f"U+{cp:04X}: not in {bdf_path}")
            continue
        dwidth, w, h, xo, yo, bitmap = fit_accent(glyphs[cp], ascent, cap)
        if dwidth not in (0, cw):
            errors.append(f"U+{cp:04X}: advance {dwidth}, cell is {cw} wide")
        x0, y0 = (i % COLUMNS) * cw, (i // COLUMNS) * ch
        for r, bits in enumerate(bitmap):
            for c in range(w):
                if not bits >> (31 - c) & 1:
                    continue
                x, y = xo + c, ascent - yo - h + r
                if 0 <= x < cw and 0 <= y < ch:
                    sheet.putpixel((x0 + x, y0 + y), 1)
                else:
                    errors.append(f"U+{cp:04X}: ink at ({x},{y}) outside the {cw}x{ch} cell")
                    break
    if errors:
        sys.exit("\n".join(errors))
    sheet.save(png_path)
    print(f"{png_path}: {len(cps)} characters, {COLUMNS}x{rows} cells of {cw}x{ch}")


if __name__ == "__main__":
    main()
