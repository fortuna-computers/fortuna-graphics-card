#include "api_doc.h"

#include "gfx.h"

#include <stdio.h>
#include <string.h>

enum {
    GRID = 16,
    MARK_COLOR = C_WHITE,
    LABEL_COLOR = C_CYAN,
    LINE_H = 15,           // a line of the 7x14 font
    BYTE_W = 28,           // a byte's box
    BYTE_H = 18,
    BYTE_STEP = 32,
    BYTE_ROW_H = 52,       // boxes and two staggered label rows
    MAX_LINES = 6,
    LEFT_X = 16,
    RIGHT_X = 336,
    COL_W = 288,
    PAGE_W = 608,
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


void api_field(ApiExample *ex, const char *label, int len)
{
    if (ex->field_count < API_MAX_FIELDS)
        ex->fields[ex->field_count++] = (ApiField){ label, (uint8_t)len };
}

// ---- Text helpers ------------------------------------------------------------

// Splits text into lines of at most `chars` characters, breaking after ", "
// or at spaces; continuation lines start with `indent` spaces. Returns the
// line count.
static int wrap(const char *text, int chars, int indent, char lines[MAX_LINES][128])
{
    int n = 0;
    const char *p = text;
    while (*p != '\0' && n < MAX_LINES) {
        int pad = n == 0 ? 0 : indent;
        int room = chars - pad;
        int len = (int)strlen(p);
        int take = len;
        if (len > room) {
            take = 0;
            for (int i = room; i > 0; i--)
                if (p[i] == ' ') {
                    take = i;
                    break;
                }
            if (take == 0)
                take = room;
        }
        snprintf(lines[n], sizeof lines[n], "%*s%.*s", pad, "", take, p);
        n++;
        p += take;
        while (*p == ' ')
            p++;
    }
    return n;
}

static int text_lines(Framebuffer *fb, int x, int y, int w, int indent, uint8_t color,
                      const char *text)
{
    char lines[MAX_LINES][128];
    int n = wrap(text, w / gfx_fortuna()->width, indent, lines);
    for (int i = 0; i < n; i++)
        gfx_text(fb, x, y + i * LINE_H, gfx_fortuna(), color, lines[i]);
    return y + n * LINE_H;
}

// The prototype on a navy band, the function's name in yellow.
static int draw_signature(Framebuffer *fb, int x, int y, int w, const ApiFunc *f)
{
    const Font *small = gfx_fortuna();
    char lines[MAX_LINES][128];
    int n = wrap(f->signature, w / small->width, 4, lines);
    fb_fill_rect(fb, (int16_t)(x - 4), (int16_t)(y - 2), (uint16_t)(w + 8),
                 (uint16_t)(n * LINE_H + 3), C_NAVY);
    for (int i = 0; i < n; i++) {
        const char *line = lines[i];
        const char *name = i == 0 ? strstr(line, f->name) : nullptr;
        if (name == nullptr) {
            gfx_text(fb, x, y + i * LINE_H, small, C_WHITE, line);
            continue;
        }
        char before[128];
        snprintf(before, sizeof before, "%.*s", (int)(name - line), line);
        int tx = gfx_text(fb, x, y, small, C_WHITE, before);
        char rest[128];
        snprintf(rest, sizeof rest, "%s", name + strlen(f->name));
        char fname[64];
        snprintf(fname, sizeof fname, "%s", f->name);
        tx = gfx_text(fb, tx, y, small, C_YELLOW, fname);
        gfx_text(fb, tx, y, small, C_WHITE, rest);
    }
    return y + n * LINE_H + 2;
}

static int draw_explain(Framebuffer *fb, int x, int y, int w, const ApiFunc *f, int max)
{
    for (int i = 0; i < API_MAX_EXPLAIN && i < max && f->explain[i] != nullptr; i++)
        y = text_lines(fb, x, y, w, 0, C_CYAN, f->explain[i]);
    return y;
}

static int draw_params(Framebuffer *fb, int x, int y, int w, const ApiFunc *f, bool footnote)
{
    const Font *small = gfx_fortuna();
    gfx_text(fb, x, y, gfx_ibm(), C_YELLOW, "Parameters");
    y += 19;
    int name_w = 0;
    for (int i = 0; i < API_MAX_PARAMS && f->params[i].name != nullptr; i++) {
        int nw = gfx_text_width(small, f->params[i].name);
        name_w = nw > name_w ? nw : name_w;
    }
    name_w += 2 * small->width;
    if (f->params[0].name == nullptr) {
        gfx_text(fb, x, y, small, C_WHITE, "none besides buf and max");
        y += LINE_H;
    }
    for (int i = 0; i < API_MAX_PARAMS && f->params[i].name != nullptr; i++) {
        gfx_text(fb, x, y, small, C_LIME, f->params[i].name);
        y = text_lines(fb, x + name_w, y, w - name_w, 0, C_WHITE, f->params[i].meaning);
    }
    if (footnote)
        y = text_lines(fb, x, y + 4, w, 0, C_BLUE,
                       "buf, max: where the bytes go and its size; returns how many "
                       "were written, or -1 when they don't fit");
    return y;
}

// ---- The bytes, field by field -------------------------------------------------

static const uint8_t field_colors[][2] = {   // box, label
    { C_BLUE, C_SKY }, { C_GREEN, C_LIME }, { C_VIOLET, C_PINK },
    { C_DARK_ORANGE, C_ORANGE }, { C_MAGENTA, C_PINK }, { C_DARK_GREEN, C_LIME },
};

static void draw_bytes(Framebuffer *fb, int x, int y, int w, const ApiExample *ex, int max_rows)
{
    const Font *small = gfx_fortuna();
    char head[48];
    snprintf(head, sizeof head, "SPI bytes: %d", ex->len);
    gfx_text(fb, x, y, gfx_ibm(), C_YELLOW, head);
    const char *note = "16-bit values: low byte first";
    if (w > 400)
        gfx_text(fb, x + w - gfx_text_width(small, note), y + 1, small, C_BLUE, note);
    y += 20;
    if (ex->len < 0) {
        gfx_text(fb, x, y, small, C_RED, "example too large");
        return;
    }
    const int per_row = w / BYTE_STEP;
    int shown = ex->len;
    if (shown > per_row * max_rows)
        shown = per_row * max_rows - 1;
    int at = 0;   // first byte of the field
    for (int k = 0; k <= ex->field_count && at < shown; k++) {
        bool labelled = k < ex->field_count;
        int len = labelled ? ex->fields[k].len : ex->len - at;
        const uint8_t *colors = k == 0 ? (const uint8_t[]){ C_RED, C_PINK }
                                       : field_colors[(k - 1) % 6];
        if (!labelled)
            colors = (const uint8_t[]){ C_NAVY, C_BLUE };
        int first_row = at / per_row;
        int seg_start = at, seg_end = at;   // the field's part on its first row
        for (int i = at; i < at + len && i < shown; i++) {
            int bx = x + (i % per_row) * BYTE_STEP, by = y + (i / per_row) * BYTE_ROW_H;
            fb_fill_rect(fb, (int16_t)bx, (int16_t)by, BYTE_W, BYTE_H, colors[0]);
            char hex[4];
            snprintf(hex, sizeof hex, "%02X", ex->bytes[i]);
            gfx_text(fb, bx + 6, by + 1, gfx_ibm(), C_WHITE, hex);
            if (i / per_row == first_row)
                seg_end = i;
        }
        if (labelled) {
            int x0 = x + (seg_start % per_row) * BYTE_STEP;
            int x1 = x + (seg_end % per_row) * BYTE_STEP + BYTE_W;
            int by = y + first_row * BYTE_ROW_H + BYTE_H + 1;
            int ly = by + 2 + (k % 2) * 14;
            fb_hline(fb, (int16_t)x0, (int16_t)by, (int16_t)(x1 - x0), colors[1]);
            // The first byte is always the command's opcode.
            const char *label = k == 0 ? "command" : ex->fields[k].label;
            int lw = gfx_text_width(small, label);
            int lx = (x0 + x1) / 2 - lw / 2;
            if (lx > x + w - lw)
                lx = x + w - lw;
            if (lx < x)
                lx = x;
            fb_line(fb, (int16_t)((x0 + x1) / 2), (int16_t)by, (int16_t)((x0 + x1) / 2),
                    (int16_t)ly, colors[1]);
            gfx_text_bg(fb, lx, ly, small, colors[1], C_BLACK, label);
        }
        at += len;
    }
    if (shown < ex->len) {
        int bx = x + (shown % per_row) * BYTE_STEP, by = y + (shown / per_row) * BYTE_ROW_H;
        gfx_text(fb, bx + 2, by + 1, small, C_WHITE, "...");
    }
}

// ---- The example ---------------------------------------------------------------

static void draw_grid(Framebuffer *fb, int ox, int oy)
{
    for (int gx = 0; gx <= API_BOX_W; gx += GRID)
        fb_line(fb, (int16_t)(ox + gx), (int16_t)oy, (int16_t)(ox + gx),
                (int16_t)(oy + API_BOX_H), C_NAVY);
    for (int gy = 0; gy <= API_BOX_H; gy += GRID)
        fb_hline(fb, (int16_t)ox, (int16_t)(oy + gy), API_BOX_W + 1, C_NAVY);
}

// Runs the example: the picture (when there is one) goes at (ox, oy).
static void run_example(Framebuffer *fb, const ApiFunc *f, ApiExample *ex, int ox, int oy)
{
    *ex = (ApiExample){ .len = -1 };
    if (f->picture)
        draw_grid(fb, ox, oy);
    f->example(ex, fb, ox, oy);
}

static int draw_call(Framebuffer *fb, int x, int y, int w, const ApiExample *ex)
{
    gfx_text(fb, x, y, gfx_ibm(), C_YELLOW, "Example");
    return text_lines(fb, x, y + 19, w, 4, C_WHITE, ex->call);
}

// ---- Pages ---------------------------------------------------------------------

static void draw_full(Framebuffer *fb, const char *section, const ApiFunc *f)
{
    // Title: the name in big letters, the command and section beside it.
    int x = LEFT_X;
    gfx_big_text(fb, x + 2, 8, gfx_vga(), f->name, 2, 2, C_NAVY);
    gfx_big_text(fb, x, 6, gfx_vga(), f->name, 2, 2, C_YELLOW);
    x += (int)strlen(f->name) * 16 + 16;
    char command[48];
    snprintf(command, sizeof command, "0x%02X  %s", f->opcode, f->command);
    gfx_text(fb, x, 6, gfx_ibm(), C_WHITE, command);
    gfx_text(fb, x, 24, gfx_fortuna(), C_SKY, section);

    int y = draw_signature(fb, LEFT_X, 48, PAGE_W, f) + 8;
    y = draw_explain(fb, LEFT_X, y, PAGE_W, f, API_MAX_EXPLAIN) + 10;

    draw_params(fb, LEFT_X, y, COL_W + 16, f, true);
    // The example runs first: it builds the call and bytes shown above it.
    // The bytes sit at the bottom (one or two rows), the picture above them.
    // The example runs first: it builds the call and bytes too.
    ApiExample ex;
    // A dry run on a 0x0 framebuffer (everything clipped) gives the length.
    ApiExample probe = { .len = -1 };
    f->example(&probe, &(Framebuffer){ 0 }, 0, 0);
    int rows = probe.len > PAGE_W / BYTE_STEP ? 2 : 1;
    int bytes_y = 462 - 20 - rows * BYTE_ROW_H;
    int box_y = bytes_y - 10 - API_BOX_H;
    run_example(fb, f, &ex, RIGHT_X, box_y);
    int call_end = draw_call(fb, RIGHT_X, y, COL_W, &ex);
    if (f->picture && call_end > box_y)
        fprintf(stderr, "demo: %s: example call runs into the picture\n", f->name);
    draw_bytes(fb, LEFT_X, bytes_y, PAGE_W, &ex, 2);
}

static void draw_half(Framebuffer *fb, int y0, const ApiFunc *f)
{
    char title[64];
    snprintf(title, sizeof title, "0x%02X  %s", f->opcode, f->command);
    int tx = gfx_text(fb, LEFT_X, y0 + 4, gfx_vga(), C_YELLOW, f->name);
    gfx_text(fb, tx + 16, y0 + 4, gfx_ibm(), C_WHITE, title);
    int y = draw_signature(fb, LEFT_X, y0 + 26, PAGE_W, f) + 6;
    y = draw_explain(fb, LEFT_X, y, PAGE_W, f, 2) + 8;
    draw_params(fb, LEFT_X, y, COL_W + 16, f, false);
    ApiExample ex;
    run_example(fb, f, &ex, 0, 0);
    int cy = draw_call(fb, RIGHT_X, y, COL_W, &ex);
    draw_bytes(fb, RIGHT_X, cy + 6, COL_W, &ex, 1);
}

void api_draw_function_page(Framebuffer *fb, const char *section, const ApiFunc *a,
                            const ApiFunc *b)
{
    fb_clear(fb, C_BLACK);
    if (b == nullptr) {
        draw_full(fb, section, a);
        return;
    }
    draw_half(fb, 0, a);
    fb_hline(fb, LEFT_X, 231, PAGE_W, C_BLUE);
    draw_half(fb, 234, b);
}
