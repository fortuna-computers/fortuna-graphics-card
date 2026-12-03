// API reference, guides: pages of their own rather than one function each.
// "First window" walks through the code that opens a window and paints it
// (the code compiles as shown, given the host's spi_send and spi_read);
// "Window manager" gathers what a WM must know about events and frames.
#include "api_doc.h"
#include "api_funcs.h"
#include "gfx.h"

#include <stdio.h>
#include <string.h>

enum { LINE_H = 14, PARA_LINE_H = 15 };

// ---- First window --------------------------------------------------------------

static const char *const first_window_code[] = {
    "uint8_t buf[256];",
    "int n = 0;",
    "#define END buf + n, sizeof buf - n   // append to buf",
    "n += fc_mode_switch(END, FC_MODE_GUI,",
    "                    FC_RESOLUTION_640X480);",
    "n += fc_create_window(END, &(FcWindow){",
    "        .id = 1, .x = 100, .y = 80, .w = 200, .h = 90,",
    "        .background = 15,                // white",
    "        .insets = { 18, 2, 2, 2 } });    // frame widths",
    "spi_send(buf, n);                 // Exposes come back",
    "FcParser p;",
    "fc_parser_init(&p);",
    "for (;;) {",
    "    FcEvent ev;               // spi_read: sends 0xFF",
    "    if (!fc_parser_feed(&p, spi_read(), &ev) ||",
    "        ev.type != FC_EV_EXPOSE || ev.window != 1)",
    "        continue;",
    "    n = fc_set_target(buf, sizeof buf, 1, ev.part);",
    "    if (ev.part == FC_PART_FRAME) {   // border, title",
    "        n += fc_rect(END, 0, 0, 200, 90, 1, true);",
    "        n += fc_text(END, 6, 2, FC_FONT_FORTUNA, 15,",
    "                FC_TRANSPARENT, \"Hello\", 5);",
    "    } else {                          // client area",
    "        n += fc_text(END, 8, 8, FC_FONT_FORTUNA, 0,",
    "                FC_TRANSPARENT, \"Hello, window!\", 14);",
    "    }",
    "    spi_send(buf, n);",
    "}",
};

// What the code does, beside it.
static const char *const first_window_notes[] = {
    "1. GUI mode: the root,",
    "   window 0, covers the",
    "   screen.",
    "2. The window: the card",
    "   fills it white and",
    "   sends an Expose per",
    "   part that shows.",
    "3. Each Expose: target",
    "   its part, paint it.",
    "   The frame's rect is",
    "   the whole window, but",
    "   frame drawing never",
    "   touches the client.",
    "4. Covered and shown",
    "   again later: more",
    "   Exposes, same code.",
};

// One code line: the comment, if any, in blue.
static void code_line(Framebuffer *fb, int x, int y, const char *line)
{
    const Font *f = gfx_fortuna();
    const char *comment = strstr(line, "//");
    char code[96];
    int len = comment != nullptr ? (int)(comment - line) : (int)strlen(line);
    snprintf(code, sizeof code, "%.*s", len, line);
    int cx = gfx_text(fb, x, y, f, C_WHITE, code);
    if (comment != nullptr)
        gfx_text(fb, cx, y, f, C_SKY, comment);
}

static void draw_first_window(Framebuffer *fb)
{
    gfx_page_title(fb, "FIRST WINDOW", "open a window, paint it on Expose",
                   "GUI mode, from the host");
    int y = 46;
    for (size_t i = 0; i < sizeof first_window_code / sizeof first_window_code[0]; i++)
        code_line(fb, 16, y + (int)i * LINE_H, first_window_code[i]);

    // The result, at its real size: border and title bar navy, client white.
    const int wx = 420, wy = 52, ww = 200, wh = 90;
    fb_fill_rect(fb, wx, wy, ww, wh, C_NAVY);
    fb_fill_rect(fb, wx + 2, wy + 18, ww - 4, wh - 20, C_WHITE);
    gfx_text(fb, wx + 6, wy + 2, gfx_fortuna(), C_WHITE, "Hello");
    gfx_text(fb, wx + 2 + 8, wy + 18 + 8, gfx_fortuna(), C_BLACK, "Hello, window!");
    for (size_t i = 0; i < sizeof first_window_notes / sizeof first_window_notes[0]; i++)
        gfx_text(fb, wx, wy + wh + 12 + (int)i * LINE_H, gfx_fortuna(),
                 first_window_notes[i][0] == ' ' ? C_CYAN : C_YELLOW, first_window_notes[i]);
}

const ApiFunc api_guide_first_window = {
    .name = "First window",
    .command = "guide",
    .explain = { "The code that opens a window and paints its frame and client area",
                 "when the card asks (Expose), with the window it draws." },
    .draw_page = draw_first_window,
};

// ---- Window manager ------------------------------------------------------------

typedef struct {
    const char *heading;
    const char *lines[4];
} Paragraph;

static const Paragraph wm_notes[] = {
    { "Events come to you first",
      { "Every key and mouse event is tagged with its window (and part): the WM handles",
        "it, passes it on to the application, or drops it. The card has no key grabs:",
        "Alt+Tab and other shortcuts are the WM's." } },
    { "Swallow both halves of a key",
      { "A key's release goes to the window its press went to, even if the focus moved",
        "since. When the WM keeps a press for itself (a shortcut), it keeps the release",
        "too, or the application sees a release without a press." } },
    { "Read the modifier bits",
      { "Every event carries ev.modifiers: bit 0 Shift, 1 Ctrl, 2 Alt, 3 Super. Read them",
        "there rather than tracking the modifier keys: their presses may have gone to",
        "another window, or been kept by the WM." } },
    { "Frames are the WM's, client areas the application's",
      { "Draw decorations after fc_set_target(id, FC_PART_FRAME): frame drawing never",
        "touches the client area. Repaint on Expose; count 0 ends a window's row." } },
    { "Let the card drag",
      { "Zone sets: title bar FC_ZONE_MOVE, edges and corners FC_ZONE_RESIZE_*, buttons",
        "FC_ZONE_BUTTON(n). The card moves windows (\"configured\" at the end), draws the",
        "rubber band (\"resize requested\": answer with configure) and sends \"frame",
        "button\" at the press and the release: act on a release with inside set." } },
    { "Focus",
      { "\"Focus changed\" comes before the raise's Exposes: redraw both title bars. A",
        "click only raises a popup, so a menu leaves the keys where they were." } },
};

static void draw_window_manager(Framebuffer *fb)
{
    gfx_page_title(fb, "WINDOW MANAGER", "what a WM needs to know",
                   "events, keys, frames, zones");
    int y = 48;
    for (size_t i = 0; i < sizeof wm_notes / sizeof wm_notes[0]; i++) {
        gfx_text(fb, 16, y, gfx_ibm(), C_YELLOW, wm_notes[i].heading);
        y += 18;
        for (int k = 0; k < 4 && wm_notes[i].lines[k] != nullptr; k++, y += PARA_LINE_H)
            gfx_text(fb, 24, y, gfx_fortuna(), C_WHITE, wm_notes[i].lines[k]);
        y += 6;
    }
}

const ApiFunc api_guide_window_manager = {
    .name = "Window manager",
    .command = "guide",
    .explain = { "What a window manager needs to know: events come to it first, keys",
                 "in pairs, modifier bits, frames, zones, focus." },
    .draw_page = draw_window_manager,
};
