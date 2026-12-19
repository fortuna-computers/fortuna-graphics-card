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

enum { WINDOW_1 = 1, WINDOW_2 = 2, POPUP = 3, PASSING = 4, CASCADE_1 = 5, CASCADE_2 = 6,
       GAME = GUI_PICTURE_GAME };

static void text(Out *o, int x, int y, uint8_t fg, const char *s)
{
    add(o, fc_text(AT(o), (int16_t)x, (int16_t)y, FC_FONT_FORTUNA, fg, FC_TRANSPARENT, s,
                   (uint16_t)strlen(s)));
}

static void target(Out *o, uint16_t window, FcPart part)
{
    add(o, fc_set_target(AT(o), window, part));
}

static void outline(Out *o, int w, int h)
{
    add(o, fc_rect(AT(o), 0, 0, (uint16_t)w, (uint16_t)h, 0, false));
}

// Frame widths the "window manager" gives app windows: a title bar and a
// thin border.
static const FcInsets FRAME = { .top = 18, .left = 3, .bottom = 3, .right = 3 };

// The close box at the title bar's right (task 17.8): frame button 0 in
// zone set 0, which new windows use. Its corners count from the right, so
// it follows the window's width. The rest of the title bar is a move zone
// (task 17.9): the close box comes first, so it wins. The bottom-right
// corner, the right border and the bottom border resize (task 17.10).
enum { CLOSE_W = 14, CLOSE_H = 13, CLOSE_RIGHT = 3, CLOSE_TOP = 3, CORNER = 10 };

static void define_zones(Out *o)
{
    const FcZone zones[] = {
        { -(CLOSE_RIGHT + CLOSE_W), CLOSE_TOP, -CLOSE_RIGHT, CLOSE_TOP + CLOSE_H,
          FC_ZONE_BUTTON(0) },
        { (int16_t)FRAME.left, 0, -(int16_t)FRAME.right, (int16_t)FRAME.top, FC_ZONE_MOVE },
        { -CORNER, -CORNER, 0, 0, FC_ZONE_RESIZE_BOTTOM_RIGHT },
        { -(int16_t)FRAME.right, 0, 0, 0, FC_ZONE_RESIZE_RIGHT },
        { 0, -(int16_t)FRAME.bottom, 0, 0, FC_ZONE_RESIZE_BOTTOM },
    };
    add(o, fc_define_zone_set(AT(o), 0, zones, sizeof zones / sizeof zones[0]));
}

// Decorations in a window's frame (frame coordinates: the outer corner).
// The bar runs over the whole window: the card keeps it out of the client.
static void paint_frame(Out *o, uint16_t window, int w, int h, const char *title)
{
    target(o, window, FC_PART_FRAME);
    add(o, fc_rect(AT(o), 0, 0, (uint16_t)w, (uint16_t)h, 3, true));
    outline(o, w, h);
    text(o, 6, 2, 15, title);
    int x = w - CLOSE_RIGHT - CLOSE_W;
    add(o, fc_rect(AT(o), (int16_t)x, CLOSE_TOP, CLOSE_W, CLOSE_H, 15, true));
    add(o, fc_rect(AT(o), (int16_t)x, CLOSE_TOP, CLOSE_W, CLOSE_H, 0, false));
    add(o, fc_line(AT(o), (int16_t)(x + 3), CLOSE_TOP + 3, (int16_t)(x + CLOSE_W - 4),
                   CLOSE_TOP + CLOSE_H - 4, 0));
    add(o, fc_line(AT(o), (int16_t)(x + 3), CLOSE_TOP + CLOSE_H - 4, (int16_t)(x + CLOSE_W - 4),
                   CLOSE_TOP + 3, 0));
}

static void paint_root(Out *o)
{
    target(o, 0, FC_PART_CLIENT);
    add(o, fc_clear(AT(o), 1));
    text(o, 8, 4, 15, "GUI mode: windows clip what they draw; frames hold the decorations");
}

// A disc much larger than the client area: only its middle shows.
static void paint_window_1(Out *o)
{
    paint_frame(o, WINDOW_1, 300, 200, "Window 1");
    target(o, WINDOW_1, FC_PART_CLIENT);
    add(o, fc_circle(AT(o), 147, 90, 140, 2, true));
}

static void paint_window_2(Out *o, bool framed)
{
    if (framed)
        paint_frame(o, WINDOW_2, 280, 220, "Window 2: insets set later");
    target(o, WINDOW_2, FC_PART_CLIENT);
    for (int i = 0; i < 12; i++)   // stripes running out of the window
        add(o, fc_line(AT(o), (int16_t)(-100 + 40 * i), 260, (int16_t)(40 * i), -40,
                       (uint8_t)(8 + i % 4)));
    if (!framed)
        text(o, 8, 6, 0, "Window 2, no frame yet");
}

// The two windows placed by the card (i = 0, 1), at their first size.
static void paint_placed(Out *o, int i)
{
    static const char *const titles[] = { "Placed by the card", "Placed next" };
    uint16_t id = (uint16_t)(CASCADE_1 + i);
    paint_frame(o, id, 170, 60, titles[i]);
    target(o, id, FC_PART_CLIENT);
    text(o, 8, 10, 0, i == 0 ? "at 24,24, focused" : "at 48,48");
}

static void create(Out *o, uint16_t id, int x, int y, int w, int h, uint8_t background,
                   uint8_t flags, FcInsets insets)
{
    add(o, fc_create_window(AT(o), &(FcWindow){ .id = id, .x = (int16_t)x, .y = (int16_t)y,
                                                .w = (uint16_t)w, .h = (uint16_t)h,
                                                .background = background, .flags = flags,
                                                .insets = insets }));
}

int gui_picture_build(uint8_t *buf, size_t max)
{
    Out o = { buf, max, 0, false };
    define_zones(&o);
    paint_root(&o);

    create(&o, WINDOW_1, 40, 40, 300, 200, 7, 0, FRAME);
    paint_window_1(&o);

    // The popup comes first, yet window 2 (normal) goes below it. Popups
    // have no frame.
    create(&o, POPUP, 420, 260, 170, 90, 14, FC_WINDOW_POPUP, (FcInsets){});
    target(&o, POPUP, FC_PART_CLIENT);
    outline(&o, 170, 90);
    text(&o, 10, 8, 0, "Popup: always above");
    text(&o, 10, 26, 0, "normal windows");

    // Window 2 starts without a frame; set insets (0x95) gives it one and
    // exposes all of it again, so the host repaints both parts.
    create(&o, WINDOW_2, 220, 150, 280, 220, 15, 0, (FcInsets){});
    paint_window_2(&o, false);
    add(&o, fc_set_insets(AT(&o), WINDOW_2, FRAME));
    paint_window_2(&o, true);

    // A window passing by: its destroy uncovers parts of window 1 and of the
    // root, which the card fills with their backgrounds and asks to repaint.
    create(&o, PASSING, 10, 180, 120, 120, 5, 0, FRAME);
    add(&o, fc_destroy_window(AT(&o), PASSING));
    paint_root(&o);
    paint_window_1(&o);

    // Two windows placed by the card (task 17.5): they cascade from the
    // top-left, at (24, 24) and (48, 48) after entering GUI mode; their
    // size is the host's, so it can paint them without waiting for the
    // "configured" events.
    for (int i = 0; i < 2; i++) {
        create(&o, (uint16_t)(CASCADE_1 + i), FC_PLACE_AUTO, FC_PLACE_AUTO, 170, 60, 11, 0, FRAME);
        paint_placed(&o, i);
    }

    // Configure (0x92, task 17.6). The popup moves down: the card copies its
    // pixels, so it isn't repainted; window 2 and the root repaint what it
    // uncovered. The second placed window grows: a resize exposes it whole,
    // so it is repainted at its new size.
    add(&o, fc_configure_window(AT(&o), POPUP, 450, 380, 170, 90));
    paint_root(&o);
    paint_window_2(&o, true);
    add(&o, fc_configure_window(AT(&o), CASCADE_2, 48, 48, 230, 76));
    paint_frame(&o, CASCADE_2, 230, 76, "Placed next, then resized");
    target(&o, CASCADE_2, FC_PART_CLIENT);
    text(&o, 8, 10, 0, "configure: 230x76");
    text(&o, 8, 30, 0, "the card exposed all of it");

    // Set focus (0x93, task 17.7) raises the first placed window over the
    // second: the card exposes what was covered of it, and the host
    // repaints it.
    add(&o, fc_set_focus(AT(&o), CASCADE_1));
    paint_placed(&o, 0);

    // Set background (0x99): the root's is the navy the host paints it
    // with, so a window passing by needs no repaint behind it: the card's
    // fill is already right (it would be black otherwise).
    add(&o, fc_set_background(AT(&o), 0, 1));
    create(&o, PASSING, 60, 300, 120, 120, 5, 0, FRAME);
    add(&o, fc_destroy_window(AT(&o), PASSING));

    // Set clip (0x9A, task 17.12): a label widget in window 2 keeps its
    // text inside its box. The text starts left of the box and runs past
    // its right side: both ends are cut mid-glyph. Set target clears the
    // clip, so the next drawing (any window's) is whole again.
    target(&o, WINDOW_2, FC_PART_CLIENT);
    add(&o, fc_rect(AT(&o), 19, 149, 152, 22, 0, false));
    add(&o, fc_set_clip(AT(&o), 20, 150, 150, 20));
    add(&o, fc_clear(AT(&o), 14));
    text(&o, 16, 153, 0, "Set clip: a label longer than its box");
    target(&o, WINDOW_2, FC_PART_CLIENT);

    // A double-buffered window (0x9B, protocol version 5): its client area
    // is drawn off screen, scrolled there (0x2E: the bands move up 8 rows,
    // red comes in below) and shown by swap window (0x9C) at the next VSync.
    // The swap comes last: commands after it would wait for that VSync.
    create(&o, GAME, GUI_PICTURE_GAME_X, GUI_PICTURE_GAME_Y, GUI_PICTURE_GAME_W,
           GUI_PICTURE_GAME_H, 0, 0, FRAME);
    paint_frame(&o, GAME, GUI_PICTURE_GAME_W, GUI_PICTURE_GAME_H, "Double buffer");
    add(&o, fc_double_buffer(AT(&o), GAME, true));
    target(&o, GAME, FC_PART_CLIENT);
    add(&o, fc_clear(AT(&o), 0));
    for (int i = 0; i < 6; i++)
        add(&o, fc_rect(AT(&o), 0, (int16_t)(40 + 10 * i), 254, 10, (uint8_t)(9 + i), true));
    add(&o, fc_scroll(AT(&o), 0, 8, 4));
    for (int i = 0; i < 8; i++) {
        add(&o, fc_rect(AT(&o), (int16_t)(8 + 30 * i), 22, 16, 16, (uint8_t)(10 + i % 5), true));
        add(&o, fc_rect(AT(&o), (int16_t)(12 + 30 * i), 26, 8, 8, 15, true));
    }
    text(&o, 6, 4, 15, "drawn off screen, swapped in");
    add(&o, fc_swap_window(AT(&o), GAME));

    return o.full ? -1 : (int)o.len;
}
