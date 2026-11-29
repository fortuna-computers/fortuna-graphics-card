#include "selection.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Besides letters, digits and anything beyond ASCII, these belong to a word,
// so a double click takes a whole path, URL or e-mail address.
static const char WORD_PUNCTUATION[] = "_-./~:@+%#=?&";

typedef enum { CLASS_BLANK, CLASS_WORD, CLASS_OTHER } CharClass;

static struct {
    char *text;
    size_t len;
} clipboard;

// The cell's character, 0 for an empty cell; the right half of a wide
// character gives the character.
static uint32_t char_at(VTerm *vt, int row, int col)
{
    VTermScreen *screen = vterm_obtain_screen(vt);
    VTermScreenCell c;
    if (!vterm_screen_get_cell(screen, (VTermPos){ .row = row, .col = col }, &c))
        return 0;
    if (c.chars[0] == (uint32_t)-1 && col > 0)
        return char_at(vt, row, col - 1);
    return c.chars[0];
}

static CharClass class_of(uint32_t ch)
{
    if (ch == 0 || ch == ' ')
        return CLASS_BLANK;
    if (ch >= 0x80 || (ch >= '0' && ch <= '9') || ((ch | 0x20) >= 'a' && (ch | 0x20) <= 'z')
        || strchr(WORD_PUNCTUATION, (int)ch) != nullptr)
        return CLASS_WORD;
    return CLASS_OTHER;
}

static int columns(VTerm *vt)
{
    int rows, cols;
    vterm_get_size(vt, &rows, &cols);
    return cols;
}

static bool before(VTermPos a, VTermPos b)
{
    return a.row < b.row || (a.row == b.row && a.col < b.col);
}

// The run of cells of the same class around p (a word, blanks or symbols).
static VTermPos word_start(VTerm *vt, VTermPos p)
{
    CharClass c = class_of(char_at(vt, p.row, p.col));
    while (p.col > 0 && class_of(char_at(vt, p.row, p.col - 1)) == c)
        p.col--;
    return p;
}

static VTermPos word_end(VTerm *vt, VTermPos p)
{
    CharClass c = class_of(char_at(vt, p.row, p.col));
    int cols = columns(vt);
    while (p.col < cols - 1 && class_of(char_at(vt, p.row, p.col + 1)) == c)
        p.col++;
    return p;
}

// From the anchor to the pointer, grown to the unit.
static void select_to(Selection *s, VTerm *vt, VTermPos to)
{
    VTermPos first = before(to, s->anchor) ? to : s->anchor;
    VTermPos last = before(to, s->anchor) ? s->anchor : to;
    switch (s->unit) {
    case SELECTION_CHARS:
        break;
    case SELECTION_WORDS:
        first = word_start(vt, first);
        last = word_end(vt, last);
        break;
    case SELECTION_LINES:
        first.col = 0;
        last.col = columns(vt) - 1;
        break;
    }
    s->start = first;
    s->end = last;
    s->shown = true;
}

void selection_begin(Selection *s, VTerm *vt, VTermPos at, SelectionUnit unit)
{
    *s = (Selection){ .unit = unit, .anchor = at, .start = at, .end = at };
    if (unit != SELECTION_CHARS)
        select_to(s, vt, at);
}

void selection_extend(Selection *s, VTerm *vt, VTermPos to)
{
    if (!s->shown && to.row == s->anchor.row && to.col == s->anchor.col)
        return;   // a click, not yet a drag
    select_to(s, vt, to);
}

// The columns selected on a row, both included (INT_MAX: to the end of the
// line); false if none.
static bool row_span(const Selection *s, int row, int *from, int *to)
{
    if (!s->shown || row < s->start.row || row > s->end.row)
        return false;
    *from = row == s->start.row ? s->start.col : 0;
    *to = row == s->end.row ? s->end.col : INT_MAX;
    return true;
}

bool selection_contains(const Selection *s, int row, int col)
{
    int from, to;
    return row_span(s, row, &from, &to) && col >= from && col <= to;
}

bool selection_touches(const Selection *s, VTermRect r)
{
    for (int row = r.start_row; row < r.end_row; row++) {
        int from, to;
        if (row_span(s, row, &from, &to) && from < r.end_col && to >= r.start_col)
            return true;
    }
    return false;
}

static size_t utf8_put(uint32_t ch, char *out)
{
    if (ch > 0x10FFFF || (ch >= 0xD800 && ch <= 0xDFFF))
        ch = 0xFFFD;
    if (ch < 0x80) {
        out[0] = (char)ch;
        return 1;
    }
    if (ch < 0x800) {
        out[0] = (char)(0xC0 | ch >> 6);
        out[1] = (char)(0x80 | (ch & 0x3F));
        return 2;
    }
    if (ch < 0x10000) {
        out[0] = (char)(0xE0 | ch >> 12);
        out[1] = (char)(0x80 | (ch >> 6 & 0x3F));
        out[2] = (char)(0x80 | (ch & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | ch >> 18);
    out[1] = (char)(0x80 | (ch >> 12 & 0x3F));
    out[2] = (char)(0x80 | (ch >> 6 & 0x3F));
    out[3] = (char)(0x80 | (ch & 0x3F));
    return 4;
}

static bool blank_from(VTerm *vt, int row, int col, int cols)
{
    for (; col < cols; col++)
        if (class_of(char_at(vt, row, col)) != CLASS_BLANK)
            return false;
    return true;
}

// One row's part of the selection; blanks at its end go when the line is
// blank from there on.
static size_t copy_row(VTerm *vt, int row, int from, int to, int cols, char *out)
{
    VTermScreen *screen = vterm_obtain_screen(vt);
    size_t len = 0, kept = 0;
    for (int col = from; col <= to; col++) {
        VTermScreenCell c;
        if (!vterm_screen_get_cell(screen, (VTermPos){ .row = row, .col = col }, &c))
            continue;
        if (c.chars[0] == (uint32_t)-1)
            continue;   // right half of a wide character: written with the left
        uint32_t ch = c.chars[0] == 0 ? ' ' : c.chars[0];
        len += utf8_put(ch, &out[len]);
        if (ch != ' ')
            kept = len;
    }
    return blank_from(vt, row, to + 1, cols) ? kept : len;
}

bool selection_copy(const Selection *s, VTerm *vt)
{
    if (!s->shown)
        return true;
    int cols = columns(vt);
    size_t rows = (size_t)(s->end.row - s->start.row + 1);
    free(clipboard.text);
    clipboard.len = 0;
    clipboard.text = malloc(rows * ((size_t)cols * 4 + 1));   // 4 bytes per character, CR
    if (clipboard.text == nullptr) {
        fprintf(stderr, "terminal: no memory to copy %zu lines\n", rows);
        return false;
    }
    const VTermState *state = vterm_obtain_state(vt);
    for (int row = s->start.row; row <= s->end.row; row++) {
        int from = 0, to = cols - 1;
        row_span(s, row, &from, &to);   // every row from start to end has a span
        if (to >= cols)
            to = cols - 1;
        clipboard.len += copy_row(vt, row, from, to, cols, &clipboard.text[clipboard.len]);
        if (row < s->end.row && !vterm_state_get_lineinfo(state, row + 1)->continuation)
            clipboard.text[clipboard.len++] = '\r';
    }
    return true;
}

const char *clipboard_text(size_t *len)
{
    *len = clipboard.len;
    return clipboard.text;
}
