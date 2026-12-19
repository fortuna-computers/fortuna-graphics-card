// Drawing commands 0x20-0x27, 0x2E (scroll) and 0x2F-0x31 (dotted, bevel) end to end: the client library builds the bytes,
// the test emulator runs them, and the result must equal the framebuffer
// primitive called directly. Also: exact wire layout of each builder, list
// commands streaming through a queue smaller than them, commands split
// across transfers, and the filled-polygon point limit.
#include "check.h"

#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm/rx_queue.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"

#include <string.h>

enum { W = 64, H = 48 };

static Framebuffer card;       // what the commands draw into
static Framebuffer expected;   // drawn with the primitives directly

static void reset(void)
{
    CHECK(comm_init(&card));
    fb_clear(&card, 0);
    fb_clear(&expected, 0);
}

static void send(const uint8_t *bytes, int len)
{
    CHECK(len > 0);
    if (len > 0)
        comm_test_transfer(bytes, nullptr, (size_t)len);
}

static bool same(void)
{
    return memcmp(card.pixels, expected.pixels, (size_t)card.stride * (size_t)card.height) == 0;
}

static bool bytes_are(const uint8_t *buf, int len, const uint8_t *want, int want_len)
{
    return len == want_len && memcmp(buf, want, (size_t)want_len) == 0;
}

static const FcPoint triangle[] = { {5, 5}, {40, 10}, {20, 40} };
static const FbPoint fb_triangle[] = { {5, 5}, {40, 10}, {20, 40} };

// ---- Wire layout -----------------------------------------------------------

static void test_builder_bytes(void)
{
    uint8_t b[64];
    CHECK(bytes_are(b, fc_clear(b, sizeof b, 7), (const uint8_t[]){ 0x20, 7 }, 2));
    CHECK(bytes_are(b, fc_pixel(b, sizeof b, -2, 300, 9),
                    (const uint8_t[]){ 0x21, 0xFE, 0xFF, 0x2C, 0x01, 9 }, 6));
    CHECK(bytes_are(b, fc_line(b, sizeof b, 1, 2, -1, 0x1234, 5),
                    (const uint8_t[]){ 0x24, 1, 0, 2, 0, 0xFF, 0xFF, 0x34, 0x12, 5 }, 10));
    CHECK(bytes_are(b, fc_circle(b, sizeof b, 10, 20, 40000, 4, true),
                    (const uint8_t[]){ 0x26, 10, 0, 20, 0, 0x40, 0x9C, 4, 1 }, 9));
    CHECK(bytes_are(b, fc_rect(b, sizeof b, 1, 2, 3, 0xFFFF, 15, false),
                    (const uint8_t[]){ 0x27, 1, 0, 2, 0, 3, 0, 0xFF, 0xFF, 15, 0 }, 11));
    const FcPoint pts[] = { {1, 2}, {-1, 3} };
    CHECK(bytes_are(b, fc_pixels(b, sizeof b, pts, 2, 6),
                    (const uint8_t[]){ 0x22, 2, 0, 6, 1, 0, 2, 0, 0xFF, 0xFF, 3, 0 }, 12));
    const FcPixel px[] = { {1, 2, 3}, {4, 5, 6} };
    CHECK(bytes_are(b, fc_pixels_colored(b, sizeof b, px, 2),
                    (const uint8_t[]){ 0x23, 2, 0, 1, 0, 2, 0, 3, 4, 0, 5, 0, 6 }, 13));
    CHECK(bytes_are(b, fc_polyline(b, sizeof b, pts, 2, 8, true),
                    (const uint8_t[]){ 0x25, 2, 0, 8, 1, 1, 0, 2, 0, 0xFF, 0xFF, 3, 0 }, 13));
    CHECK(bytes_are(b, fc_dotted_line(b, sizeof b, 1, 2, -1, 0x1234, 5),
                    (const uint8_t[]){ 0x2F, 1, 0, 2, 0, 0xFF, 0xFF, 0x34, 0x12, 5 }, 10));
    CHECK(bytes_are(b, fc_dotted_rect(b, sizeof b, -2, 3, 0xFFFF, 4, 9),
                    (const uint8_t[]){ 0x30, 0xFE, 0xFF, 3, 0, 0xFF, 0xFF, 4, 0, 9 }, 10));
    CHECK(bytes_are(b, fc_bevel_rect(b, sizeof b, 1, -2, 3, 0x0102, 15, 8),
                    (const uint8_t[]){ 0x31, 1, 0, 0xFE, 0xFF, 3, 0, 2, 1, 15, 8 }, 11));
    CHECK(bytes_are(b, fc_scroll(b, sizeof b, -3, 0x0102, 6),
                    (const uint8_t[]){ 0x2E, 0xFD, 0xFF, 2, 1, 6 }, 6));
}

static void test_builder_limits(void)
{
    uint8_t b[16];
    const FcPoint pts[] = { {1, 2}, {3, 4} };
    const FcPixel px[] = { {1, 2, 3} };
    CHECK(fc_clear(b, 1, 0) == -1);
    CHECK(fc_pixel(b, 5, 0, 0, 0) == -1);
    CHECK(fc_line(b, 9, 0, 0, 0, 0, 0) == -1);
    CHECK(fc_circle(b, 8, 0, 0, 0, 0, false) == -1);
    CHECK(fc_rect(b, 10, 0, 0, 0, 0, 0, false) == -1);
    CHECK(fc_pixels(b, 11, pts, 2, 0) == -1);
    CHECK(fc_pixels(b, 12, pts, 2, 0) == 12);
    CHECK(fc_pixels_colored(b, 7, px, 1) == -1);
    CHECK(fc_polyline(b, 12, pts, 2, 0, false) == -1);
    CHECK(fc_scroll(b, 5, 0, 0, 0) == -1);
    CHECK(fc_dotted_line(b, 9, 0, 0, 0, 0, 0) == -1);
    CHECK(fc_dotted_rect(b, 9, 0, 0, 0, 0, 0) == -1);
    CHECK(fc_bevel_rect(b, 10, 0, 0, 0, 0, 0, 0) == -1);
    CHECK(fc_bevel_rect(b, 11, 0, 0, 0, 0, 0, 0) == 11);
    CHECK(fc_clear(nullptr, 10, 0) == -1);
    CHECK(fc_pixels(b, sizeof b, nullptr, 1, 0) == -1);
    CHECK(fc_pixels(b, sizeof b, nullptr, 0, 0) == 4);   // empty list is fine
    CHECK(fc_polyline(b, sizeof b, nullptr, 2, 0, true) == -1);
}

// ---- Each command equals its primitive -------------------------------------

static void test_clear_and_pixel(void)
{
    reset();
    uint8_t b[16];
    send(b, fc_clear(b, sizeof b, 3));
    send(b, fc_pixel(b, sizeof b, 10, 20, 12));
    send(b, fc_pixel(b, sizeof b, -1, 5, 12));   // clipped
    fb_clear(&expected, 3);
    fb_set_pixel(&expected, 10, 20, 12);
    CHECK(same());
}

static void test_line(void)
{
    reset();
    uint8_t b[16];
    send(b, fc_line(b, sizeof b, -100, 3, 200, 40, 9));   // clipped at both ends
    fb_line(&expected, -100, 3, 200, 40, 9);
    CHECK(same());
}

static void test_rect(void)
{
    reset();
    uint8_t b[16];
    send(b, fc_rect(b, sizeof b, 2, 3, 20, 10, 4, true));
    send(b, fc_rect(b, sizeof b, 2, 3, 20, 10, 15, false));
    send(b, fc_rect(b, sizeof b, 30, 30, 0, 10, 15, true));   // zero width: nothing
    fb_fill_rect(&expected, 2, 3, 20, 10, 4);
    fb_rect(&expected, 2, 3, 20, 10, 15);
    CHECK(same());

    // Sizes are unsigned on the wire: 65535 wide from INT16_MIN crosses the screen.
    reset();
    send(b, fc_rect(b, sizeof b, INT16_MIN, 10, UINT16_MAX, 5, 9, false));
    fb_rect(&expected, INT16_MIN, 10, UINT16_MAX, 5, 9);
    CHECK(same());
    CHECK(fb_get_pixel(&card, 0, 10) == 9);
}

static void test_dotted_and_bevel(void)
{
    reset();
    uint8_t b[16];
    send(b, fc_bevel_rect(b, sizeof b, -3, 2, 40, 20, 15, 8));
    send(b, fc_dotted_rect(b, sizeof b, 3, 5, 31, 13, 1));
    send(b, fc_dotted_line(b, sizeof b, 63, 30, -9, 30, 4));
    send(b, fc_dotted_line(b, sizeof b, 41, 50, 41, -1, 4));
    send(b, fc_dotted_line(b, sizeof b, 0, 0, 10, 10, 4));   // slanted: dropped
    send(b, fc_pixel(b, sizeof b, 1, 1, 6));                 // the stream goes on
    fb_bevel_rect(&expected, -3, 2, 40, 20, 15, 8);
    fb_dotted_rect(&expected, 3, 5, 31, 13, 1);
    fb_dotted_line(&expected, 63, 30, -9, 30, 4);
    fb_dotted_line(&expected, 41, 50, 41, -1, 4);
    fb_set_pixel(&expected, 1, 1, 6);
    CHECK(same());
}

// Scroll moves what earlier commands drew: same result as fb_scroll.
static void test_scroll(void)
{
    reset();
    uint8_t b[16];
    send(b, fc_rect(b, sizeof b, 5, 5, 30, 20, 7, true));
    send(b, fc_scroll(b, sizeof b, -3, 4, 2));
    send(b, fc_scroll(b, sizeof b, 0, -1, 9));
    fb_fill_rect(&expected, 5, 5, 30, 20, 7);
    fb_scroll(&expected, -3, 4, 2);
    fb_scroll(&expected, 0, -1, 9);
    CHECK(same());
    CHECK(fb_get_pixel(&card, 8, 2) == 7);   // (5, 5) moved right 3, up 4, down 1
    CHECK(fb_get_pixel(&card, 0, 10) == 2);
    CHECK(fb_get_pixel(&card, 10, 0) == 9);
}

static void test_circle(void)
{
    reset();
    uint8_t b[16];
    send(b, fc_circle(b, sizeof b, 20, 20, 12, 5, true));
    send(b, fc_circle(b, sizeof b, 45, 20, 10, 6, false));
    send(b, fc_circle(b, sizeof b, 60, 40, 0, 8, false));   // radius 0: one pixel
    fb_fill_circle(&expected, 20, 20, 12, 5);
    fb_circle(&expected, 45, 20, 10, 6);
    fb_set_pixel(&expected, 60, 40, 8);
    CHECK(same());

    // Radius above INT16_MAX: the edge of a circle centred far to the left.
    reset();
    send(b, fc_circle(b, sizeof b, INT16_MIN, 20, 32768 + 30, 7, false));
    fb_circle(&expected, INT16_MIN, 20, 32768 + 30, 7);
    CHECK(same());
    CHECK(fb_get_pixel(&card, 30, 20) == 7);
}

static void test_pixel_lists(void)
{
    reset();
    uint8_t b[64];
    const FcPoint pts[] = { {1, 1}, {2, 3}, {70, 3}, {63, 47} };
    const FcPixel px[] = { {5, 5, 1}, {6, 5, 2}, {-6, 5, 3}, {7, 5, 15} };
    send(b, fc_pixels(b, sizeof b, pts, 4, 11));
    send(b, fc_pixels_colored(b, sizeof b, px, 4));
    for (int i = 0; i < 4; i++) {
        fb_set_pixel(&expected, pts[i].x, pts[i].y, 11);
        fb_set_pixel(&expected, px[i].x, px[i].y, px[i].color);
    }
    CHECK(same());
}

static void test_polyline_and_polygon(void)
{
    reset();
    uint8_t b[64];
    send(b, fc_polyline(b, sizeof b, triangle, 3, 6, true));
    send(b, fc_polyline(b, sizeof b, triangle, 3, 14, false));
    fb_fill_polygon(&expected, fb_triangle, 3, 6);
    fb_polyline(&expected, fb_triangle, 3, 14);
    CHECK(same());

    // One point: a pixel, as fb_polyline.
    reset();
    send(b, fc_polyline(b, sizeof b, triangle, 1, 9, false));
    fb_set_pixel(&expected, 5, 5, 9);
    CHECK(same());
}

// ---- Streaming and framing --------------------------------------------------

static bool info_comes_back(void)
{
    uint8_t cmd[1];
    fc_info(cmd, sizeof cmd);
    comm_test_transfer(cmd, nullptr, 1);
    uint8_t tx[FC_EVENT_MAX_SIZE];
    uint8_t rx[FC_EVENT_MAX_SIZE];
    memset(tx, 0xFF, sizeof tx);
    comm_test_transfer(tx, rx, sizeof tx);
    return rx[0] == 3;   // info
}

// A pixel list far larger than the receive queue streams through as it
// arrives, with nothing dropped, and the dispatcher returns to commands.
static void test_list_larger_than_queue(void)
{
    enum { COUNT = 3000 };   // 12 004 bytes; the queue holds FORTUNA_SPI_QUEUE_SIZE
    static_assert(4 + 4 * COUNT > FORTUNA_SPI_QUEUE_SIZE);
    static FcPoint pts[COUNT];
    static uint8_t cmd[4 + 4 * COUNT];
    for (int i = 0; i < COUNT; i++)
        pts[i] = (FcPoint){ (int16_t)(i % W), (int16_t)(i / W) };
    reset();
    int len = fc_pixels(cmd, sizeof cmd, pts, COUNT, 13);
    CHECK(len == (int)sizeof cmd);
    for (int sent = 0; sent < len; sent += 1000) {
        int n = len - sent < 1000 ? len - sent : 1000;
        comm_test_transfer(cmd + sent, nullptr, (size_t)n);
        CHECK(!comm_busy());
    }
    CHECK(rxq_count() == 0);
    CHECK(rxq_take_dropped() == 0);
    for (int i = 0; i < COUNT; i++)
        fb_set_pixel(&expected, pts[i].x, pts[i].y, 13);
    CHECK(same());
    CHECK(info_comes_back());
}

// A command arriving one byte per transfer runs once, when complete.
static void test_split_across_transfers(void)
{
    reset();
    uint8_t b[64];
    int len = fc_polyline(b, sizeof b, triangle, 3, 6, true);
    for (int i = 0; i < len; i++) {
        comm_test_transfer(&b[i], nullptr, 1);
        if (i < len - 1)
            CHECK(fb_get_pixel(&card, 20, 20) == 0);
    }
    fb_fill_polygon(&expected, fb_triangle, 3, 6);
    CHECK(same());
}

static void test_empty_lists(void)
{
    reset();
    uint8_t b[64];
    send(b, fc_pixels(b, sizeof b, nullptr, 0, 5));
    send(b, fc_pixels_colored(b, sizeof b, nullptr, 0));
    send(b, fc_polyline(b, sizeof b, nullptr, 0, 5, true));
    send(b, fc_polyline(b, sizeof b, nullptr, 0, 5, false));
    send(b, fc_pixel(b, sizeof b, 3, 4, 2));   // still read as a command
    fb_set_pixel(&expected, 3, 4, 2);
    CHECK(same());
}

// Filled polygons take at most 256 points: more draws nothing, but the
// points are still consumed, so the next command runs.
static void test_polygon_point_limit(void)
{
    enum { MAX = 256 };
    static FcPoint pts[MAX + 1];
    static FbPoint fb_pts[MAX];
    static uint8_t cmd[5 + 4 * (MAX + 1)];
    // A zigzag across the screen (even-odd fill makes a row of triangles).
    for (int i = 0; i <= MAX; i++) {
        int16_t x = (int16_t)(4 + i * 56 / MAX);
        int16_t y = (int16_t)(i % 2 ? 10 : 30);
        pts[i] = (FcPoint){ x, y };
        if (i < MAX)
            fb_pts[i] = (FbPoint){ x, y };
    }

    reset();
    send(cmd, fc_polyline(cmd, sizeof cmd, pts, MAX, 7, true));
    CHECK(fb_fill_polygon(&expected, fb_pts, MAX, 7));
    CHECK(same());

    reset();
    send(cmd, fc_polyline(cmd, sizeof cmd, pts, MAX + 1, 7, true));
    uint8_t b[16];
    send(b, fc_pixel(b, sizeof b, 1, 1, 3));
    fb_set_pixel(&expected, 1, 1, 3);
    CHECK(same());
    CHECK(rxq_count() == 0);
}

// comm_init forgets a list half received: the next bytes are a command.
static void test_reset_mid_list(void)
{
    reset();
    uint8_t b[64];
    const FcPoint pts[] = { {1, 1}, {2, 2}, {3, 3} };
    int len = fc_pixels(b, sizeof b, pts, 3, 9);
    comm_test_transfer(b, nullptr, (size_t)len - 4);   // last point missing
    reset();
    send(b, fc_pixel(b, sizeof b, 10, 10, 4));
    fb_set_pixel(&expected, 10, 10, 4);
    CHECK(same());
}

int main(void)
{
    CHECK(fb_init(&card, W, H));
    CHECK(fb_init(&expected, W, H));
    test_builder_bytes();
    test_builder_limits();
    test_clear_and_pixel();
    test_line();
    test_rect();
    test_dotted_and_bevel();
    test_circle();
    test_scroll();
    test_pixel_lists();
    test_polyline_and_polygon();
    test_list_larger_than_queue();
    test_split_across_transfers();
    test_empty_lists();
    test_polygon_point_limit();
    test_reset_mid_list();
    comm_stop();
    fb_free(&card);
    fb_free(&expected);
    return check_exit_code();
}
