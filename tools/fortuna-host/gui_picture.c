#include "gui_picture.h"

#include "fortuna_client.h"

#include <string.h>

// Appends one builder's bytes; a builder that doesn't fit marks the whole
// picture as failed.
typedef struct {
    uint8_t *buf;
    size_t max;
    size_t len;
    bool full;
} Out;

static void add(Out *o, int n)
{
    if (n < 0)
        o->full = true;
    else
        o->len += (size_t)n;
}

#define AT(o) ((o)->buf + (o)->len), ((o)->max - (o)->len)

enum { WINDOW_1 = 1, WINDOW_2 = 2, POPUP = 3, PASSING = 4 };

static void text(Out *o, int x, int y, uint8_t fg, const char *s)
{
    add(o, fc_text(AT(o), (int16_t)x, (int16_t)y, FC_FONT_FORTUNA, fg, FC_TRANSPARENT, s,
                   (uint16_t)strlen(s)));
}

static void target(Out *o, uint16_t window)
{
    add(o, fc_set_target(AT(o), window, FC_PART_CLIENT));
}

static void outline(Out *o, int w, int h)
{
    add(o, fc_rect(AT(o), 0, 0, (uint16_t)w, (uint16_t)h, 0, false));
}

static void paint_root(Out *o)
{
    target(o, 0);
    add(o, fc_clear(AT(o), 1));
    text(o, 8, 4, 15, "GUI mode: windows clip what they draw (task 17.3)");
}

// A disc much larger than the window: only its middle shows.
static void paint_window_1(Out *o)
{
    target(o, WINDOW_1);
    add(o, fc_circle(AT(o), 150, 110, 140, 2, true));
    outline(o, 300, 200);
    text(o, 8, 6, 15, "Window 1");
}

static void create(Out *o, uint16_t id, int x, int y, int w, int h, uint8_t background, uint8_t flags)
{
    add(o, fc_create_window(AT(o), &(FcWindow){ .id = id, .x = (int16_t)x, .y = (int16_t)y,
                                                .w = (uint16_t)w, .h = (uint16_t)h,
                                                .background = background, .flags = flags }));
}

int gui_picture_build(uint8_t *buf, size_t max)
{
    Out o = { buf, max, 0, false };
    paint_root(&o);

    create(&o, WINDOW_1, 40, 40, 300, 200, 7, 0);
    paint_window_1(&o);

    // The popup comes first, yet window 2 (normal) goes below it.
    create(&o, POPUP, 420, 260, 170, 90, 14, FC_WINDOW_POPUP);
    target(&o, POPUP);
    outline(&o, 170, 90);
    text(&o, 10, 8, 0, "Popup: always above");
    text(&o, 10, 26, 0, "normal windows");

    create(&o, WINDOW_2, 220, 150, 280, 220, 15, 0);
    target(&o, WINDOW_2);
    for (int i = 0; i < 12; i++)   // stripes running out of the window
        add(&o, fc_line(AT(&o), (int16_t)(-100 + 40 * i), 260, (int16_t)(40 * i), -40,
                        (uint8_t)(8 + i % 4)));
    outline(&o, 280, 220);
    text(&o, 8, 6, 0, "Window 2");

    // A window passing by: its destroy uncovers parts of window 1 and of the
    // root, which the card fills with their backgrounds and asks to repaint.
    create(&o, PASSING, 10, 180, 120, 120, 5, 0);
    add(&o, fc_destroy_window(AT(&o), PASSING));
    paint_root(&o);
    paint_window_1(&o);

    return o.full ? -1 : (int)o.len;
}
