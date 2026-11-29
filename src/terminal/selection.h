// Text selection and the card's clipboard (task 9.12, doc/modules/terminal.md
// § Copy and paste). The selection runs in reading order from one cell to
// another, grown to whole words (double click) or whole lines (triple
// click); the clipboard holds the text last copied, kept on the card.
#pragma once

#include <vterm.h>

#include <stddef.h>

typedef enum {
    SELECTION_CHARS,   // a drag: cell by cell
    SELECTION_WORDS,   // double click: whole words
    SELECTION_LINES,   // triple click: whole lines
} SelectionUnit;

typedef struct {
    bool shown;            // something is selected (and highlighted)
    SelectionUnit unit;
    VTermPos anchor;       // where the drag started
    VTermPos start, end;   // the cells selected, both included, start first
} Selection;

// Starts at a cell. A word or line selection shows at once; a character
// selection only once the pointer moves to another cell.
void selection_begin(Selection *s, VTerm *vt, VTermPos at, SelectionUnit unit);

// The pointer is now over cell to (the drag goes on).
void selection_extend(Selection *s, VTerm *vt, VTermPos to);

bool selection_contains(const Selection *s, int row, int col);

// Whether any cell of r is selected.
bool selection_touches(const Selection *s, VTermRect r);

// Copies the selected text to the clipboard as UTF-8: blanks at the end of
// a line are dropped, lines end with CR (what Enter sends) unless the next
// one is the same line wrapped, and the last line has no CR. Returns false,
// after logging why, if there is no memory for it (the clipboard is then
// empty).
bool selection_copy(const Selection *s, VTerm *vt);

// The clipboard's text and its length in bytes (0 = nothing copied yet).
const char *clipboard_text(size_t *len);
