#include "api_doc.h"

#include "gfx.h"

#include <stdio.h>
#include <string.h>

enum {
    COL_X0 = 16,
    COL_X1 = 334,
    COL_W = 290,
    ROW_Y0 = 50,
    ROW_Y1 = 258,
    HEX_PER_LINE = 14,
    HEX_LINES = 2,
    BOX_Y = 70,     // below the entry's top
    GRID = 16,
    MARK_COLOR = C_WHITE,
    LABEL_COLOR = C_CYAN,
};

// Labels sit on a black box and stay inside the example's area.
void api_label(Framebuffer *fb, int ox, int oy, int x, int y, const char *text)
{
    const Font *f = gfx_fortuna();
    int w = gfx_text_width(f, text);
    if (x > API_BOX_W - w)
        x = API_BOX_W - w;
    if (x < 0)
        x = 0;
    if (y > API_BOX_H - f->height)
        y = API_BOX_H - f->height;
    if (y < 0)
        y = 0;
    gfx_text_bg(fb, ox + x, oy + y, f, LABEL_COLOR, C_BLACK, text);
}

void api_mark_label(Framebuffer *fb, int ox, int oy, int x, int y, const char *label,
                    ApiLabelPlace place)
{
    const Font *f = gfx_fortuna();
    int px = ox + x, py = oy + y;
    fb_hline(fb, (int16_t)(px - 2), (int16_t)py, 5, MARK_COLOR);
    fb_line(fb, (int16_t)px, (int16_t)(py - 2), (int16_t)px, (int16_t)(py + 2), MARK_COLOR);
    int w = gfx_text_width(f, label);
    switch (place) {
    case API_LABEL_ABOVE: api_label(fb, ox, oy, x - w / 2, y - 4 - f->height, label); break;
    case API_LABEL_BELOW: api_label(fb, ox, oy, x - w / 2, y + 4, label); break;
    case API_LABEL_LEFT:
    case API_LABEL_ON: api_label(fb, ox, oy, x - 5 - w, y - f->height / 2, label); break;
    }
}

void api_mark_point(Framebuffer *fb, int ox, int oy, int x, int y, ApiLabelPlace place)
{
    char label[24];
    snprintf(label, sizeof label, "(%d,%d)", x, y);
    api_mark_label(fb, ox, oy, x, y, label, place);
}

void api_dimension_h(Framebuffer *fb, int ox, int oy, int x, int y, int len, const char *name,
                     ApiLabelPlace place)
{
    int px = ox + x, py = oy + y;
    fb_hline(fb, (int16_t)px, (int16_t)py, (int16_t)(len + 1), MARK_COLOR);
    fb_line(fb, (int16_t)px, (int16_t)(py - 3), (int16_t)px, (int16_t)(py + 3), MARK_COLOR);
    fb_line(fb, (int16_t)(px + len), (int16_t)(py - 3), (int16_t)(px + len), (int16_t)(py + 3),
            MARK_COLOR);
    char label[24];
    snprintf(label, sizeof label, "%s=%d", name, len);
    const Font *f = gfx_fortuna();
    int ly = place == API_LABEL_ABOVE ? y - 4 - f->height : y - f->height / 2;
    api_label(fb, ox, oy, x + len / 2 - gfx_text_width(f, label) / 2, ly, label);
}

void api_dimension_v(Framebuffer *fb, int ox, int oy, int x, int y, int len, const char *name)
{
    int px = ox + x, py = oy + y;
    fb_line(fb, (int16_t)px, (int16_t)py, (int16_t)px, (int16_t)(py + len), MARK_COLOR);
    fb_hline(fb, (int16_t)(px - 3), (int16_t)py, 7, MARK_COLOR);
    fb_hline(fb, (int16_t)(px - 3), (int16_t)(py + len), 7, MARK_COLOR);
    char label[24];
    snprintf(label, sizeof label, "%s=%d", name, len);
    const Font *f = gfx_fortuna();
    api_label(fb, ox, oy, x + 5, y + len / 2 - f->height / 2, label);
}

static void draw_entry(Framebuffer *fb, int x, int y, const ApiEntry *e)
{
    const Font *ibm = gfx_ibm();
    const Font *small = gfx_fortuna();

    char opcode[8];
    snprintf(opcode, sizeof opcode, "0x%02X ", e->opcode);
    int tx = gfx_text(fb, x, y, ibm, C_YELLOW, opcode);
    gfx_text(fb, tx, y, ibm, C_WHITE, e->name);
    gfx_text(fb, x + COL_W - gfx_text_width(small, e->note), y + 1, small, C_SKY, e->note);

    // The example's area: a navy grid every 16 pixels, as in a graph paper.
    int ox = x, oy = y + BOX_Y;
    for (int gx = 0; gx <= API_BOX_W; gx += GRID)
        fb_line(fb, (int16_t)(ox + gx), (int16_t)oy, (int16_t)(ox + gx),
                (int16_t)(oy + API_BOX_H), C_NAVY);
    for (int gy = 0; gy <= API_BOX_H; gy += GRID)
        fb_hline(fb, (int16_t)ox, (int16_t)(oy + gy), API_BOX_W + 1, C_NAVY);
    // The example fills in the call and bytes shown above it.
    ApiExample ex = { .len = -1 };
    e->example(&ex, fb, ox, oy);

    int cx = gfx_text(fb, x, y + 20, small, C_WHITE, ex.call);
    fb_fill_rect(fb, (int16_t)(cx + 6), (int16_t)(y + 22), 9, 9, ex.color);
    if (ex.len < 0) {
        gfx_text(fb, x, y + 36, small, C_RED, "example too large");
        return;
    }
    // Longer commands show their start and their length.
    int shown = ex.len;
    char total[24] = "";
    if (ex.len > HEX_PER_LINE * HEX_LINES) {
        shown = HEX_PER_LINE * HEX_LINES - 4;
        snprintf(total, sizeof total, " ... %d bytes", ex.len);
    }
    char lines[HEX_LINES][64];
    int n = gfx_hex_lines(ex.bytes, shown, HEX_PER_LINE, lines, HEX_LINES);
    for (int i = 0; i < n; i++) {
        int end = gfx_text(fb, x, y + 36 + i * 14, small, C_LIME, lines[i]);
        if (i == n - 1)
            gfx_text(fb, end, y + 36 + i * 14, small, C_GREEN, total);
    }
}

void api_draw_page(Framebuffer *fb, const char *title, const ApiEntry *entries, int count)
{
    fb_clear(fb, C_BLACK);
    gfx_page_title(fb, title, "API reference \u00B7 client library call \u00B7 SPI bytes",
                   "b,n: the output buffer and its size");
    static const int xs[] = { COL_X0, COL_X1, COL_X0, COL_X1 };
    static const int ys[] = { ROW_Y0, ROW_Y0, ROW_Y1, ROW_Y1 };
    for (int i = 0; i < count && i < 4; i++)
        draw_entry(fb, xs[i], ys[i], &entries[i]);
}
