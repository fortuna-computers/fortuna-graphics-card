// Drawing one terminal cell: a glyph with the text attributes libvterm keeps
// (doc/modules/terminal.md § Text attributes). Pure drawing: the colors
// arrive already chosen (inverse and bright bold applied by the caller).
#pragma once

#include "fonts/font.h"
#include "framebuffer/framebuffer.h"
#include "terminal.h"

typedef struct {
    uint8_t fg, bg;       // card colors
    bool bold;            // drawn twice, as the bold style says (not for TERMINAL_BOLD_BRIGHT)
    bool italic;          // shifted as the italic style says
    bool underline;       // a row of pixels near the bottom, in fg
    bool strike;          // a row of pixels across the middle, in fg
} CellLook;

// Draws the glyph (null = a blank cell) with its top-left corner at (x, y),
// filling the whole font cell. Shifted pixels are clipped to the cell.
void cell_draw(Framebuffer *fb, int x, int y, const Font *font, const uint8_t *glyph,
               const CellLook *look, TerminalBold bold_style, TerminalItalic italic_style);

// The cursor's shapes on top of a cell already drawn: a bar along the left
// edge or an underline, in color.
void cell_draw_bar(Framebuffer *fb, int x, int y, const Font *font, uint8_t color);
void cell_draw_underline(Framebuffer *fb, int x, int y, const Font *font, uint8_t color);
