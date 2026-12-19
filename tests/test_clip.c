// Set clip (0x9A) through the test emulator: every drawing command (0x20-
// 0x2B) cut at the clip rectangle, text cut mid-glyph, the intersection
// with what the target part shows (covered by another window, the frame
// part), reset by set target, by destroying the target and by a mode
// switch, width or height 0, a clip that follows its window, Exposes and
// background fills unaffected, and graphics mode (the screen as window 0).
#include "check.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"
#include "images/fvb.h"
#include "output/output.h"

#include <stdlib.h>
#include <string.h>

static Framebuffer card;

enum { BG = 1, INK = 7 };

// Window 1: (100, 100), 200x150, no frame, background BG. The clip used
// below, in its client coordinates, and where it lands on screen.
enum { WIN_X = 100, WIN_Y = 100, WIN_W = 200, WIN_H = 150 };
enum { CLIP_X = 20, CLIP_Y = 10, CLIP_W = 50, CLIP_H = 30 };

static void send(const uint8_t *bytes, int len)
{
    CHECK(len > 0);
    if (len > 0)
        comm_test_transfer(bytes, nullptr, (size_t)len);
}

// Reads the event stream until it is idle; returns how many events were
// parsed (up to max).
static int events(FcEvent *out, int max)
{
    uint8_t idle[64], rx[64];
    memset(idle, 0xFF, sizeof idle);
    FcParser parser;
    fc_parser_init(&parser);
    int n = 0;
    bool more = true;
    while (more) {
        comm_test_transfer(idle, rx, sizeof rx);
        more = false;
        for (size_t i = 0; i < sizeof rx; i++) {
            FcEvent ev;
            more |= rx[i] != 0xFF;
            if (fc_parser_feed(&parser, rx[i], &ev) && n < max)
                out[n++] = ev;
        }
    }
    return n;
}

static void flush(void)
{
    FcEvent ev[16];
    events(ev, 16);
}

static void set_target(uint16_t window, FcPart part)
{
    uint8_t b[4];
    send(b, fc_set_target(b, sizeof b, window, part));
}

static void set_clip(int x, int y, int w, int h)
{
    uint8_t b[9];
    send(b, fc_set_clip(b, sizeof b, (int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h));
}

static void clear(uint8_t color)
{
    uint8_t b[2];
    send(b, fc_clear(b, sizeof b, color));
}

static void create(FcWindow w)
{
    uint8_t b[24];
    send(b, fc_create_window(b, sizeof b, &w));
}

static uint8_t pixel(int x, int y)
{
    return fb_get_pixel(&card, (int16_t)x, (int16_t)y);
}

// Pixels of a screen rectangle all of one color.
static bool area_is(int x, int y, int w, int h, uint8_t color)
{
    for (int v = y; v < y + h; v++)
        for (int u = x; u < x + w; u++)
            if (pixel(u, v) != color)
                return false;
    return true;
}

// Every screen pixel outside the rectangle is `outside`, and at least one
// inside is something else (the command drew there).
static bool drew_only_inside(int x, int y, int w, int h, uint8_t outside)
{
    bool drew = false;
    for (int v = 0; v < card.height; v++)
        for (int u = 0; u < card.width; u++) {
            bool in = u >= x && u < x + w && v >= y && v < y + h;
            if (!in && pixel(u, v) != outside)
                return false;
            drew |= in && pixel(u, v) != outside;
        }
    return drew;
}

static void start_card(FcMode mode)
{
    fb_free(&card);
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(comm_init(&card));
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, mode, FC_RESOLUTION_640X480));
}

// GUI mode, the root black, window 1 targeted with the clip set.
static void start_gui(void)
{
    start_card(FC_MODE_GUI);
    create((FcWindow){ .id = 1, .x = WIN_X, .y = WIN_Y, .w = WIN_W, .h = WIN_H,
                       .background = BG });
    flush();
    set_target(1, FC_PART_CLIENT);
    set_clip(CLIP_X, CLIP_Y, CLIP_W, CLIP_H);
}

// Window 1 back to its background, then the clip again.
static void repaint(void)
{
    set_target(1, FC_PART_CLIENT);
    clear(BG);
    CHECK(area_is(WIN_X, WIN_Y, WIN_W, WIN_H, BG));
    set_clip(CLIP_X, CLIP_Y, CLIP_W, CLIP_H);
}

// What the clip shows on screen of window 1, the rest of the screen being
// the window's background and the root's black.
static bool drew_in_clip(void)
{
    int x = WIN_X + CLIP_X, y = WIN_Y + CLIP_Y;
    if (!area_is(WIN_X, WIN_Y, WIN_W, CLIP_Y, BG) || pixel(WIN_X - 1, y) != 0)
        return false;
    // Black around the window: treat the window's own area as the "outside"
    // color by checking it in two steps.
    for (int v = WIN_Y; v < WIN_Y + WIN_H; v++)
        for (int u = WIN_X; u < WIN_X + WIN_W; u++) {
            bool in = u >= x && u < x + CLIP_W && v >= y && v < y + CLIP_H;
            if (!in && pixel(u, v) != BG)
                return false;
        }
    for (int v = 0; v < card.height; v++)
        for (int u = 0; u < card.width; u++) {
            bool in_window = u >= WIN_X && u < WIN_X + WIN_W && v >= WIN_Y && v < WIN_Y + WIN_H;
            if (!in_window && pixel(u, v) != 0)
                return false;
        }
    for (int v = y; v < y + CLIP_H; v++)
        for (int u = x; u < x + CLIP_W; u++)
            if (pixel(u, v) != BG)
                return true;
    return false;
}

// An FVB image of w x h pixels, all INK (raw), uploaded to slot.
static void upload_solid(uint16_t slot, uint16_t w, uint16_t h)
{
    uint8_t *pixels = malloc((size_t)w * h);
    memset(pixels, INK, (size_t)w * h);
    size_t size = FVB_HEADER_SIZE + fvb_raw_size(w, h);
    uint8_t *fvb = malloc(size);
    fvb_write_header(&(fvb_header){ .version = FVB_VERSION, .width = w, .height = h,
                                    .transparent = 255, .format = FVB_RAW },
                     fvb);
    fvb_pack_raw(pixels, w, h, fvb + FVB_HEADER_SIZE);
    size_t max = 7 + size;
    uint8_t *b = malloc(max);
    send(b, fc_upload_image(b, max, slot, fvb, (uint32_t)size));
    free(b);
    free(fvb);
    free(pixels);
}

static void test_builder(void)
{
    uint8_t b[9];
    CHECK(fc_set_clip(b, sizeof b, -2, 300, 0x1234, 0) == 9);
    const uint8_t want[9] = { 0x9A, 0xFE, 0xFF, 0x2C, 0x01, 0x34, 0x12, 0x00, 0x00 };
    CHECK(memcmp(b, want, sizeof want) == 0);
    CHECK(fc_set_clip(b, 8, 0, 0, 1, 1) == -1);
}

// Each drawing command, drawn well past the clip, lands only inside it.
static void test_each_command(void)
{
    start_gui();
    uint8_t b[64];

    clear(5);   // 0x20 fills exactly the clip
    CHECK(area_is(WIN_X + CLIP_X, WIN_Y + CLIP_Y, CLIP_W, CLIP_H, 5));
    CHECK(drew_in_clip());

    repaint();
    send(b, fc_pixel(b, sizeof b, CLIP_X + 1, CLIP_Y + 1, INK));
    send(b, fc_pixel(b, sizeof b, CLIP_X - 1, CLIP_Y + 1, INK));
    send(b, fc_pixel(b, sizeof b, CLIP_X + CLIP_W, CLIP_Y + 1, INK));
    CHECK(drew_in_clip() && pixel(WIN_X + CLIP_X + 1, WIN_Y + CLIP_Y + 1) == INK);

    repaint();
    const FcPoint points[] = { { CLIP_X, CLIP_Y }, { 0, 0 }, { CLIP_X, CLIP_Y + CLIP_H } };
    send(b, fc_pixels(b, sizeof b, points, 3, INK));
    CHECK(drew_in_clip() && pixel(WIN_X + CLIP_X, WIN_Y + CLIP_Y) == INK);

    repaint();
    const FcPixel colored[] = { { CLIP_X + CLIP_W - 1, CLIP_Y, INK }, { 199, 149, INK } };
    send(b, fc_pixels_colored(b, sizeof b, colored, 2));
    CHECK(drew_in_clip());

    repaint();
    send(b, fc_line(b, sizeof b, 0, CLIP_Y + 5, WIN_W - 1, CLIP_Y + 5, INK));
    CHECK(drew_in_clip());
    CHECK(area_is(WIN_X + CLIP_X, WIN_Y + CLIP_Y + 5, CLIP_W, 1, INK));

    repaint();
    const FcPoint triangle[] = { { -50, -50 }, { 300, 0 }, { 0, 300 } };
    send(b, fc_polyline(b, sizeof b, triangle, 3, INK, true));
    CHECK(drew_in_clip() && area_is(WIN_X + CLIP_X, WIN_Y + CLIP_Y, CLIP_W, CLIP_H, INK));

    repaint();
    send(b, fc_circle(b, sizeof b, CLIP_X, CLIP_Y, 100, INK, true));
    CHECK(drew_in_clip() && area_is(WIN_X + CLIP_X, WIN_Y + CLIP_Y, CLIP_W, CLIP_H, INK));

    repaint();
    send(b, fc_rect(b, sizeof b, -10, -10, 400, 400, INK, true));
    CHECK(drew_in_clip() && area_is(WIN_X + CLIP_X, WIN_Y + CLIP_Y, CLIP_W, CLIP_H, INK));

    repaint();
    const char *text = "MMMMMMMMMMMM";   // 12 x 7 px from x = 17: past both edges
    send(b, fc_text(b, sizeof b, CLIP_X - 3, CLIP_Y + 2, FC_FONT_FORTUNA, INK, 0, text,
                    (uint16_t)strlen(text)));
    CHECK(drew_in_clip());

    repaint();
    send(b, fc_dotted_line(b, sizeof b, -1, CLIP_Y + 4, WIN_W - 1, CLIP_Y + 4, INK));
    CHECK(drew_in_clip());
    CHECK(pixel(WIN_X + CLIP_X, WIN_Y + CLIP_Y + 4) == INK);
    CHECK(pixel(WIN_X + CLIP_X + 1, WIN_Y + CLIP_Y + 4) == BG);

    repaint();
    send(b, fc_dotted_rect(b, sizeof b, CLIP_X - 2, CLIP_Y - 2, CLIP_W + 4, CLIP_H + 4, INK));
    CHECK(area_is(WIN_X, WIN_Y, WIN_W, WIN_H, BG));   // the ring is all outside

    repaint();
    send(b, fc_bevel_rect(b, sizeof b, CLIP_X - 1, CLIP_Y, CLIP_W + 2, CLIP_H + 1, INK, 2));
    CHECK(area_is(WIN_X + CLIP_X, WIN_Y + CLIP_Y, CLIP_W, 1, INK));   // top row only
    CHECK(area_is(WIN_X + CLIP_X, WIN_Y + CLIP_Y + 1, CLIP_W, CLIP_H - 1, BG));
    CHECK(pixel(WIN_X + CLIP_X - 1, WIN_Y + CLIP_Y) == BG);

    upload_solid(0, 120, 80);   // at (-20, -20): over the whole clip
    repaint();
    send(b, fc_image(b, sizeof b, -20, -20, 0));
    CHECK(drew_in_clip() && area_is(WIN_X + CLIP_X, WIN_Y + CLIP_Y, CLIP_W, CLIP_H, INK));

    repaint();
    send(b, fc_image_advanced(b, sizeof b, -20, -20, 0,
                              &(FcImageOptions){ .flip_h = true, .rotation = FC_ROTATE_180 }));
    CHECK(drew_in_clip() && area_is(WIN_X + CLIP_X, WIN_Y + CLIP_Y, CLIP_W, CLIP_H, INK));

    repaint();
    enum { RW = 120, RH = 80 };
    uint8_t packed[RW / 2 * RH];
    memset(packed, INK << 4 | INK, sizeof packed);
    size_t max = 9 + sizeof packed;
    uint8_t *raw = malloc(max);
    send(raw, fc_raw_pixels(raw, max, 1, 1, RW, RH, packed));   // odd x: half-byte edges
    free(raw);
    CHECK(drew_in_clip() && area_is(WIN_X + CLIP_X, WIN_Y + CLIP_Y, CLIP_W, CLIP_H, INK));
}

// A dotted line's parity is in the target's coordinates: on a window at an
// odd screen x, the dots land on odd screen columns.
static void test_dotted_parity_in_target(void)
{
    start_card(FC_MODE_GUI);
    create((FcWindow){ .id = 2, .x = 301, .y = 51, .w = 20, .h = 20, .background = BG });
    flush();
    set_target(2, FC_PART_CLIENT);
    uint8_t b[16];
    send(b, fc_dotted_line(b, sizeof b, 0, 0, 19, 0, INK));
    send(b, fc_dotted_line(b, sizeof b, 0, 1, 0, 19, INK));
    CHECK(pixel(301, 51) == INK && pixel(302, 51) == BG && pixel(303, 51) == INK);
    CHECK(pixel(301, 52) == BG && pixel(301, 53) == INK);
}

// Text is cut at the pixel: a glyph straddling the clip's left edge shows
// its right part only, one straddling the right edge its left part.
static void test_text_cut_mid_glyph(void)
{
    start_gui();
    uint8_t b[64];
    const char *text = "MMMMMMMMMMMM";
    int tx = CLIP_X - 3, ty = CLIP_Y + 2;   // the first glyph's cell: x 17-23
    send(b, fc_text(b, sizeof b, (int16_t)tx, (int16_t)ty, FC_FONT_FORTUNA, INK, 2, text,
                    (uint16_t)strlen(text)));
    int left = WIN_X + CLIP_X, right = left + CLIP_W;
    for (int v = WIN_Y + ty; v < WIN_Y + ty + 14; v++) {
        CHECK(pixel(left - 1, v) == BG && pixel(right, v) == BG);
        CHECK(pixel(left, v) != BG && pixel(right - 1, v) != BG);   // ink or the text's background
    }
    // Without the clip, the same text draws its whole first glyph.
    set_target(1, FC_PART_CLIENT);
    send(b, fc_text(b, sizeof b, (int16_t)tx, (int16_t)ty, FC_FONT_FORTUNA, INK, 2, text,
                    (uint16_t)strlen(text)));
    CHECK(pixel(left - 3, WIN_Y + ty) != BG && pixel(right + 5, WIN_Y + ty) != BG);
}

// The clip meets what the part shows: a window on top keeps its pixels,
// and a clip past the window's edges stops at the window.
static void test_covered_window(void)
{
    start_card(FC_MODE_GUI);
    create((FcWindow){ .id = 1, .x = 100, .y = 100, .w = 200, .h = 150, .background = BG });
    create((FcWindow){ .id = 2, .x = 140, .y = 120, .w = 40, .h = 40, .background = 2 });
    flush();
    set_target(1, FC_PART_CLIENT);
    set_clip(20, 10, 100, 40);   // screen (120, 110)-(220, 150), window 2 inside it
    clear(5);
    CHECK(area_is(120, 110, 100, 10, 5) && area_is(120, 120, 20, 30, 5));
    CHECK(area_is(140, 120, 40, 30, 2) && area_is(180, 120, 40, 30, 5));
    CHECK(pixel(119, 110) == BG && pixel(220, 110) == BG && pixel(120, 150) == BG);

    set_target(1, FC_PART_CLIENT);
    set_clip(-50, -50, 1000, 1000);   // bigger than the window: the window's area
    clear(6);
    CHECK(area_is(100, 100, 200, 20, 6) && pixel(99, 100) == 0 && pixel(300, 249) == 0);
    CHECK(area_is(140, 120, 40, 40, 2) && pixel(299, 249) == 6);
}

// On the frame part the clip is in frame coordinates and never reaches the
// client area.
static void test_frame_part(void)
{
    start_card(FC_MODE_GUI);
    create((FcWindow){ .id = 1, .x = 100, .y = 100, .w = 200, .h = 150, .background = BG,
                       .insets = { .top = 20, .left = 3, .bottom = 3, .right = 3 } });
    flush();
    set_target(1, FC_PART_FRAME);
    set_clip(10, 5, 50, 50);   // the title bar from y 5 and the client below it
    clear(5);
    CHECK(area_is(110, 105, 50, 15, 5));
    CHECK(area_is(110, 120, 50, 35, BG) && pixel(109, 105) == BG && pixel(110, 104) == BG);
}

// Set target clears the clip, even onto the same target; so does
// destroying the target (no target is left, and a clip without one is
// dropped).
static void test_reset(void)
{
    start_gui();
    set_target(1, FC_PART_CLIENT);
    clear(5);
    CHECK(area_is(WIN_X, WIN_Y, WIN_W, WIN_H, 5));

    set_clip(0, 0, 10, 10);
    set_target(0, FC_PART_CLIENT);   // the root: the whole screen, minus window 1
    clear(3);
    CHECK(pixel(0, 0) == 3 && pixel(639, 479) == 3 && pixel(WIN_X, WIN_Y) == 5);

    set_target(1, FC_PART_CLIENT);
    set_clip(0, 0, 10, 10);
    uint8_t b[24];
    send(b, fc_destroy_window(b, sizeof b, 1));
    set_clip(0, 0, 10, 10);   // no target: dropped
    create((FcWindow){ .id = 1, .x = WIN_X, .y = WIN_Y, .w = WIN_W, .h = WIN_H,
                       .background = BG });
    flush();
    set_target(1, FC_PART_CLIENT);
    clear(4);
    CHECK(area_is(WIN_X, WIN_Y, WIN_W, WIN_H, 4));
}

// Width or height 0: nothing is drawn until the clip changes.
static void test_empty_clip(void)
{
    start_gui();
    uint8_t b[16];
    set_clip(10, 10, 0, 50);
    clear(5);
    send(b, fc_rect(b, sizeof b, 0, 0, WIN_W, WIN_H, 5, true));
    set_clip(10, 10, 50, 0);
    clear(5);
    CHECK(area_is(WIN_X, WIN_Y, WIN_W, WIN_H, BG));
    set_clip(10, 10, 1, 1);
    clear(5);
    CHECK(pixel(WIN_X + 10, WIN_Y + 10) == 5 && pixel(WIN_X + 11, WIN_Y + 10) == BG);
}

// The clip is in the part's coordinates, so it moves with its window; a
// window change keeps it. Exposes and the card's background fills ignore
// it.
static void test_follows_window_and_exposes(void)
{
    start_gui();
    uint8_t b[24];
    send(b, fc_configure_window(b, sizeof b, 1, 300, 200, WIN_W, WIN_H));
    flush();
    clear(5);
    CHECK(area_is(300 + CLIP_X, 200 + CLIP_Y, CLIP_W, CLIP_H, 5));
    CHECK(pixel(300 + CLIP_X - 1, 200 + CLIP_Y) == BG);

    // A window over window 1 goes away: window 1's uncovered part is filled
    // and exposed whole, not just inside the clip.
    create((FcWindow){ .id = 2, .x = 300, .y = 200, .w = 100, .h = 100, .background = 2 });
    flush();
    send(b, fc_destroy_window(b, sizeof b, 2));
    FcEvent ev[8];
    int n = events(ev, 8);
    CHECK(n == 1 && ev[0].type == FC_EV_EXPOSE && ev[0].window == 1 && ev[0].expose.w == 100
          && ev[0].expose.h == 100);
    CHECK(area_is(300, 200, 100, 100, BG));
    // The clip is still there (window 1 stayed the target).
    clear(6);
    CHECK(area_is(300 + CLIP_X, 200 + CLIP_Y, CLIP_W, CLIP_H, 6));
    CHECK(pixel(300, 200) == BG);
}

// Graphics mode: the clip cuts drawing on the screen (window 0), off-screen
// parts dropped; a mode switch clears it, and a switch to GUI mode starts
// without one.
static void test_graphics_mode(void)
{
    start_card(FC_MODE_SINGLE);
    set_clip(-5, -5, 15, 10);   // on screen: (0, 0)-(10, 5)
    clear(5);
    CHECK(drew_only_inside(0, 0, 10, 5, 0) && area_is(0, 0, 10, 5, 5));
    uint8_t b[16];
    send(b, fc_rect(b, sizeof b, 0, 0, 640, 480, 6, true));
    CHECK(drew_only_inside(0, 0, 10, 5, 0) && area_is(0, 0, 10, 5, 6));
    set_clip(600, 470, 100, 100);
    clear(7);
    CHECK(area_is(600, 470, 40, 10, 7) && pixel(599, 470) == 0 && pixel(0, 0) == 6);

    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    clear(4);
    CHECK(area_is(0, 0, 640, 480, 4));

    set_clip(0, 0, 0, 0);
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_GUI, FC_RESOLUTION_640X480));
    flush();
    clear(3);
    CHECK(area_is(0, 0, 640, 480, 3));
}

// GUI mode back to graphics mode: the GUI clip is gone.
static void test_gui_clip_gone_after_mode_switch(void)
{
    start_gui();
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    clear(4);
    CHECK(area_is(0, 0, 640, 480, 4));
}

int main(void)
{
    test_builder();
    test_each_command();
    test_dotted_parity_in_target();
    test_text_cut_mid_glyph();
    test_covered_window();
    test_frame_part();
    test_reset();
    test_empty_clip();
    test_follows_window_and_exposes();
    test_graphics_mode();
    test_gui_clip_gone_after_mode_switch();
    comm_stop();
    output_stop();
    fb_free(&card);
    return check_exit_code();
}
