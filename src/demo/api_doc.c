#include "api_doc.h"

#include "comm/events.h"
#include "gfx.h"

#include <stdio.h>
#include <string.h>

const char api_buf_max_note[] =
    "buf, max: where the bytes go and its size; returns how many were written, or -1 when "
    "they don't fit";

enum {
    GRID = 16,
    MARK_COLOR = C_WHITE,
    LABEL_COLOR = C_CYAN,
    LINE_H = 15,           // a line of the 7x14 font
    BYTE_W = 28,           // a byte's box
    BYTE_H = 18,
    BYTE_STEP = 32,
    LABEL_ROWS = 3,
    MAX_LINES = 6,
    LINE_CHARS = 128,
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
static int wrap(const char *text, int chars, int indent, char lines[MAX_LINES][LINE_CHARS])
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

// The Pico's core 0 draws the pages on a 4 KB stack, with core 1's stack
// right below it: the large buffers here are static, not on the stack (the
// demo draws from one thread only).
static char lines[MAX_LINES][LINE_CHARS];

static int text_lines(Framebuffer *fb, int x, int y, int w, int indent, uint8_t color,
                      const char *text)
{
    int n = wrap(text, w / gfx_fortuna()->width, indent, lines);
    for (int i = 0; i < n; i++)
        gfx_text(fb, x, y + i * LINE_H, gfx_fortuna(), color, lines[i]);
    return y + n * LINE_H;
}

// The prototype on a navy band, the function's name in yellow.
static int draw_signature(Framebuffer *fb, int x, int y, int w, const ApiFunc *f)
{
    const Font *small = gfx_fortuna();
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
    // An event's "signature" is the struct the parser fills: fields.
    bool fields = strchr(f->signature, '(') == nullptr;
    gfx_text(fb, x, y, gfx_ibm(), C_YELLOW, fields ? "Fields" : "Parameters");
    y += 19;
    int name_w = 0;
    for (int i = 0; i < API_MAX_PARAMS && f->params[i].name != nullptr; i++) {
        int nw = gfx_text_width(small, f->params[i].name);
        name_w = nw > name_w ? nw : name_w;
    }
    name_w += 2 * small->width;
    if (f->params[0].name == nullptr) {
        gfx_text(fb, x, y, small, C_WHITE, fields ? "none" : "none besides buf and max");
        y += LINE_H;
    }
    for (int i = 0; i < API_MAX_PARAMS && f->params[i].name != nullptr; i++) {
        gfx_text(fb, x, y, small, C_LIME, f->params[i].name);
        y = text_lines(fb, x + name_w, y, w - name_w, 0, C_WHITE, f->params[i].meaning);
    }
    if (footnote)
        y = text_lines(fb, x, y + 4, w, 0, C_BLUE, api_buf_max_note);
    return y;
}

// ---- The bytes, field by field -------------------------------------------------

static const uint8_t field_colors[][2] = {   // box, label
    { C_BLUE, C_SKY }, { C_GREEN, C_LIME }, { C_VIOLET, C_PINK },
    { C_DARK_ORANGE, C_ORANGE }, { C_MAGENTA, C_PINK }, { C_DARK_GREEN, C_LIME },
};

void api_field_colors(int k, uint8_t *box, uint8_t *label)
{
    const uint8_t *colors = k == 0  ? (const uint8_t[]){ C_RED, C_PINK }
                            : k < 0 ? (const uint8_t[]){ C_NAVY, C_BLUE }
                                    : field_colors[(k - 1) % 6];
    *box = colors[0];
    *label = colors[1];
}

// The example's bytes as boxes, a color per field, each field's label under
// its first byte row on the first of three label rows with room. Each byte
// row is as tall as its labels need. Returns the y below the last row; on a
// 0x0 framebuffer it only measures.
static int draw_bytes(Framebuffer *fb, int x, int y, int w, const ApiExample *ex, int max_rows,
                      bool event)
{
    const Font *small = gfx_fortuna();
    char head[48];
    snprintf(head, sizeof head, event ? "Bytes from the card: %d" : "SPI bytes: %d", ex->len);
    gfx_text(fb, x, y, gfx_ibm(), C_YELLOW, head);
    const char *note = "16-bit values: low byte first";
    if (w > 400)
        gfx_text(fb, x + w - gfx_text_width(small, note), y + 1, small, C_BLUE, note);
    y += 20;
    if (ex->len < 0) {
        gfx_text(fb, x, y, small, C_RED, "example too large");
        return y + LINE_H;
    }
    const int per_row = w / BYTE_STEP;
    int shown = ex->len;
    if (shown > per_row * max_rows)
        shown = per_row * max_rows - 1;
    int row_y[8] = { y };          // top of each byte row
    int rows_used[8] = { 0 };      // label rows used under each byte row
    int taken[LABEL_ROWS];         // label rows taken up to (x), current byte row
    int taken_row = -1;
    int at = 0;                    // the field's first byte
    // Labels go on last, over every tick line.
    static struct {
        int x, y;
        uint8_t color;
        const char *text;
    } labels[API_MAX_FIELDS];
    int label_count = 0;
    for (int k = 0; k <= ex->field_count && at < shown; k++) {
        bool labelled = k < ex->field_count;
        int len = labelled ? ex->fields[k].len : ex->len - at;
        uint8_t colors[2];
        api_field_colors(labelled ? k : -1, &colors[0], &colors[1]);
        int first_row = at / per_row;
        if (first_row > taken_row) {
            for (int r = taken_row + 1; r <= first_row && r < 8; r++)
                if (r > 0)
                    row_y[r] = row_y[r - 1] + BYTE_H + 6 + rows_used[r - 1] * 14;
            for (int r = 0; r < LABEL_ROWS; r++)
                taken[r] = x - 8;
            taken_row = first_row;
        }
        int last = at + len - 1 < shown - 1 ? at + len - 1 : shown - 1;
        int seg_end = last / per_row == first_row ? last : (first_row + 1) * per_row - 1;
        int x0 = x + (at % per_row) * BYTE_STEP;
        int x1 = x + (seg_end % per_row) * BYTE_STEP + BYTE_W;
        // The label first: it decides how tall this byte row is.
        if (labelled) {
            const char *label = k == 0 && !event ? "command" : ex->fields[k].label;
            int lw = gfx_text_width(small, label);
            int lx = (x0 + x1) / 2 - lw / 2;
            if (lx > x + w - lw)
                lx = x + w - lw;
            if (lx < x)
                lx = x;
            int r = 0;
            while (r < LABEL_ROWS - 1 && lx < taken[r] + 6)
                r++;
            taken[r] = lx + lw;
            if (r + 1 > rows_used[first_row])
                rows_used[first_row] = r + 1;
            int by = row_y[first_row] + BYTE_H + 1;
            int ly = by + 2 + r * 14;
            fb_hline(fb, (int16_t)x0, (int16_t)by, (int16_t)(x1 - x0), colors[1]);
            fb_line(fb, (int16_t)((x0 + x1) / 2), (int16_t)by, (int16_t)((x0 + x1) / 2),
                    (int16_t)ly, colors[1]);
            labels[label_count++] = (typeof(labels[0])){ lx, ly, colors[1], label };
        }
        for (int i = at; i <= last; i++) {
            int r = i / per_row;
            if (r > taken_row) {   // a field running on into the next byte row
                row_y[r] = row_y[r - 1] + BYTE_H + 6 + rows_used[r - 1] * 14;
                for (int t = 0; t < LABEL_ROWS; t++)
                    taken[t] = x - 8;
                taken_row = r;
            }
            int bx = x + (i % per_row) * BYTE_STEP;
            fb_fill_rect(fb, (int16_t)bx, (int16_t)row_y[r], BYTE_W, BYTE_H, colors[0]);
            char hex[4];
            snprintf(hex, sizeof hex, "%02X", ex->bytes[i]);
            gfx_text(fb, bx + 6, row_y[r] + 1, gfx_ibm(), C_WHITE, hex);
        }
        at += len;
    }
    for (int i = 0; i < label_count; i++)
        gfx_text_bg(fb, labels[i].x, labels[i].y, small, labels[i].color, C_BLACK,
                    labels[i].text);
    int last_row = (shown - 1) / per_row;
    if (shown < ex->len) {
        int bx = x + (shown % per_row) * BYTE_STEP;
        gfx_text(fb, bx + 2, row_y[last_row] + 1, small, C_WHITE, "...");
    }
    return row_y[last_row] + BYTE_H + 6 + rows_used[last_row] * 14;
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

void api_run_example(Framebuffer *fb, const ApiFunc *f, ApiExample *ex, int ox, int oy)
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
    if (f->event)
        snprintf(command, sizeof command, "%s", f->command);
    else
        snprintf(command, sizeof command, "0x%02X  %s", f->opcode, f->command);
    gfx_text(fb, x, 6, gfx_ibm(), C_WHITE, command);
    gfx_text(fb, x, 24, gfx_fortuna(), C_SKY, section);

    int y = draw_signature(fb, LEFT_X, 48, PAGE_W, f) + 8;
    y = draw_explain(fb, LEFT_X, y, PAGE_W, f, API_MAX_EXPLAIN) + 10;

    draw_params(fb, LEFT_X, y, COL_W + 16, f, !f->event);
    // The example runs first: it builds the call and bytes shown above it.
    // The bytes sit at the bottom (one or two rows), the picture above them.
    // The example runs first: it builds the call and bytes too.
    static ApiExample ex, probe;
    // A dry run on a 0x0 framebuffer (everything clipped) gives the length.
    probe = (ApiExample){ .len = -1 };
    f->example(&probe, &(Framebuffer){ 0 }, 0, 0);
    int bytes_h = draw_bytes(&(Framebuffer){ 0 }, LEFT_X, 0, PAGE_W, &probe, 2, f->event);
    int bytes_y = 466 - bytes_h;
    int box_y = bytes_y - 10 - API_BOX_H;
    api_run_example(fb, f, &ex, RIGHT_X, box_y);
    int call_end = draw_call(fb, RIGHT_X, y, COL_W, &ex);
    if (f->picture && call_end > box_y)
        fprintf(stderr, "demo: %s: example call runs into the picture\n", f->name);
    draw_bytes(fb, LEFT_X, bytes_y, PAGE_W, &ex, 2, f->event);
}

void api_draw_function_page(Framebuffer *fb, const char *section, const ApiFunc *f)
{
    fb_clear(fb, C_BLACK);
    if (f->draw_page != nullptr)
        f->draw_page(fb);
    else
        draw_full(fb, section, f);
}

// ---- Event examples ------------------------------------------------------------

void api_put8(ApiExample *ex, uint8_t v)
{
    if (ex->len >= 0 && ex->len < (int)sizeof ex->bytes)
        ex->bytes[ex->len++] = v;
}

void api_put16(ApiExample *ex, uint16_t v)
{
    api_put8(ex, (uint8_t)v);
    api_put8(ex, (uint8_t)(v >> 8));
}

void api_put32(ApiExample *ex, uint32_t v)
{
    api_put16(ex, (uint16_t)v);
    api_put16(ex, (uint16_t)(v >> 16));
}

void api_put_event_start(ApiExample *ex, uint8_t type, bool pressed, uint8_t modifiers)
{
    api_put8(ex, type);
    api_put8(ex, event_flags(pressed, modifiers));
}

bool api_parse_event(const ApiExample *ex, FcEvent *out)
{
    static FcParser p;   // static: 250 bytes, and core 0 has a 4 KB stack
    fc_parser_init(&p);
    bool done = false;
    for (int i = 0; i < ex->len; i++)
        done = fc_parser_feed(&p, ex->bytes[i], out) || done;
    return done;
}

void api_show_lines(Framebuffer *fb, int ox, int oy, const char *const *lines, int n)
{
    for (int i = 0; i < n; i++)
        api_label(fb, ox, oy, 6, 4 + i * 17, lines[i]);
}
