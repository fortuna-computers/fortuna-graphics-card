// Screenshot read-back (0x03 start, 0x04 next) through the test emulator:
// the chunks put together are an FVB file that decodes to the screen (RLE
// for flat pictures, raw for noise), a rectangle (odd corner and width,
// clipped at the screen's edge, off-screen), the shown buffer with double
// buffering, GUI mode, chunk sizes and the last flag, "next" without a
// capture, restart, a mode switch dropping it, terminal mode, input events
// between chunks, and the client parser.
#include "check.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"
#include "images/fvb.h"
#include "input/input.h"
#include "input/input_core.h"
#include "output/output.h"

#include <stdlib.h>
#include <string.h>

static Framebuffer card;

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
    CHECK(parser.len == 0);
    return n;
}

static void flush(void)
{
    FcEvent ev[16];
    events(ev, 16);
}

static void start_card(FcMode mode)
{
    fb_free(&card);
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(input_start(&card));
    CHECK(comm_init(&card));
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, mode, FC_RESOLUTION_640X480));
    flush();
}

static void screenshot_start(int x, int y, int w, int h)
{
    uint8_t b[9];
    send(b, fc_screenshot_start(b, sizeof b, (uint16_t)x, (uint16_t)y, (uint16_t)w, (uint16_t)h));
}

// One "next": the single chunk event it brings back.
static FcScreenshotChunk next_chunk(void)
{
    uint8_t b[1];
    send(b, fc_screenshot_next(b, sizeof b));
    FcEvent ev[2];
    int n = events(ev, 2);
    CHECK(n == 1 && ev[0].type == FC_EV_SCREENSHOT);
    if (n != 1 || ev[0].type != FC_EV_SCREENSHOT)
        return (FcScreenshotChunk){ .last = true };
    return ev[0].screenshot;
}

static bool empty_last(void)
{
    FcScreenshotChunk c = next_chunk();
    return c.last && c.length == 0;
}

// The whole file, chunk by chunk; every chunk but the last is full. Returns
// its size (0 on failure).
static size_t capture(uint8_t *file, size_t max, int *chunks)
{
    size_t size = 0;
    *chunks = 0;
    for (;;) {
        FcScreenshotChunk c = next_chunk();
        ++*chunks;
        if (size + c.length > max)
            return 0;
        memcpy(file + size, c.data, c.length);
        size += c.length;
        if (c.last)
            return size;
        CHECK(c.length == FC_SCREENSHOT_CHUNK_MAX);
    }
}

static uint8_t shown(int x, int y)
{
    uint8_t byte = fb_shown(&card)[y * card.stride + x / 2];
    return x % 2 == 0 ? byte >> 4 : byte & 0x0F;
}

static uint8_t file[2 * 640 * 480 + FVB_HEADER_SIZE];
static uint8_t pixels[640 * 480];

// The file decodes to a w x h image equal to the shown screen at (x, y), in
// the format expected.
static bool file_shows(size_t size, int x, int y, int w, int h, uint8_t format)
{
    fvb_header header;
    if (size < FVB_HEADER_SIZE || !fvb_parse_header(file, &header))
        return false;
    if (header.width != w || header.height != h || header.format != format
        || header.transparent != FVB_NO_TRANSPARENCY)
        return false;
    if (!fvb_decode(&header, file + FVB_HEADER_SIZE, size - FVB_HEADER_SIZE, pixels))
        return false;
    for (int v = 0; v < h; v++)
        for (int u = 0; u < w; u++)
            if (pixels[v * w + u] != shown(x + u, y + v))
                return false;
    return true;
}

// Colored boxes on color 1: flat, so RLE wins.
static void draw_boxes(void)
{
    uint8_t b[16];
    send(b, fc_clear(b, sizeof b, 1));
    for (int i = 0; i < 8; i++)
        send(b, fc_rect(b, sizeof b, (int16_t)(i * 70 + 3), (int16_t)(i * 50 + 1), 61, 37,
                        (uint8_t)(i + 2), true));
}

// Every pixel different from its neighbor: raw wins.
static void draw_noise(void)
{
    unsigned seed = 12345;
    for (int y = 0; y < card.height; y++)
        for (int x = 0; x < card.width; x++) {
            seed = seed * 1103515245 + 12345;
            fb_set_pixel(&card, (int16_t)x, (int16_t)y, (uint8_t)(seed >> 16 & 0x0F));
        }
}

static void test_builders(void)
{
    uint8_t b[9];
    CHECK(fc_screenshot_start(b, sizeof b, 0x0102, 3, 0x0405, 6) == 9);
    CHECK(b[0] == 0x03 && b[1] == 0x02 && b[2] == 0x01 && b[3] == 3 && b[4] == 0
          && b[5] == 0x05 && b[6] == 0x04 && b[7] == 6 && b[8] == 0);
    CHECK(fc_screenshot_start(b, 8, 0, 0, 0, 0) == -1);
    CHECK(fc_screenshot_next(b, sizeof b) == 1 && b[0] == 0x04);
    CHECK(fc_screenshot_next(b, 0) == -1);
}

// The parser: a chunk event is 3 bytes plus its length, flags bit 6 = last.
static void test_parser(void)
{
    FcParser p;
    fc_parser_init(&p);
    uint8_t e[] = { 10, 0x40, 3, 'F', 'B', 1, 0xFF };
    FcEvent ev;
    bool done = false;
    for (size_t i = 0; i < 6; i++)
        done = fc_parser_feed(&p, e[i], &ev);
    CHECK(done && ev.type == FC_EV_SCREENSHOT && ev.screenshot.last
          && ev.screenshot.length == 3 && ev.screenshot.data[0] == 'F' && ev.screenshot.data[2] == 1);
    CHECK(!fc_parser_feed(&p, e[6], &ev));   // idle after it
    uint8_t empty[] = { 10, 0x00, 0 };
    done = false;
    for (size_t i = 0; i < sizeof empty; i++)
        done = fc_parser_feed(&p, empty[i], &ev);
    CHECK(done && !ev.screenshot.last && ev.screenshot.length == 0);
}

static void test_whole_screen_rle(void)
{
    start_card(FC_MODE_SINGLE);
    draw_boxes();
    screenshot_start(0, 0, 0, 0);
    int chunks;
    size_t size = capture(file, sizeof file, &chunks);
    CHECK(file_shows(size, 0, 0, 640, 480, FVB_RLE));
    CHECK(size < FVB_HEADER_SIZE + 640 * 480 / 2);
    CHECK(chunks == (int)(size + FC_SCREENSHOT_CHUNK_MAX - 1) / FC_SCREENSHOT_CHUNK_MAX);
    CHECK(empty_last());   // finished: nothing more
}

static void test_whole_screen_raw(void)
{
    start_card(FC_MODE_SINGLE);
    draw_noise();
    screenshot_start(0, 0, 0, 0);
    int chunks;
    size_t size = capture(file, sizeof file, &chunks);
    CHECK(size == FVB_HEADER_SIZE + 640 * 480 / 2);
    CHECK(file_shows(size, 0, 0, 640, 480, FVB_RAW));
}

// An odd corner and width (raw rows end in a half byte), and a rectangle
// clipped at the bottom-right corner.
static void test_rectangles(void)
{
    start_card(FC_MODE_SINGLE);
    draw_noise();
    int chunks;
    screenshot_start(33, 17, 101, 29);
    CHECK(file_shows(capture(file, sizeof file, &chunks), 33, 17, 101, 29, FVB_RAW));
    screenshot_start(600, 470, 100, 100);
    CHECK(file_shows(capture(file, sizeof file, &chunks), 600, 470, 40, 10, FVB_RAW));
    screenshot_start(639, 479, 1, 1);
    size_t size = capture(file, sizeof file, &chunks);
    CHECK(chunks == 1 && file_shows(size, 639, 479, 1, 1, FVB_RAW));

    draw_boxes();
    screenshot_start(1, 1, 77, 55);
    CHECK(file_shows(capture(file, sizeof file, &chunks), 1, 1, 77, 55, FVB_RLE));

    // Off the screen, or a width or height of 0 (not all four): nothing.
    screenshot_start(640, 0, 10, 10);
    CHECK(empty_last());
    screenshot_start(0, 480, 10, 10);
    CHECK(empty_last());
    screenshot_start(10, 10, 0, 10);
    CHECK(empty_last());
}

// Double buffering: the buffer on screen, not the one being drawn.
static void test_double_buffer(void)
{
    start_card(FC_MODE_DOUBLE);
    uint8_t b[16];
    send(b, fc_clear(b, sizeof b, 9));   // into the back buffer
    CHECK(fb_get_pixel(&card, 0, 0) == 9 && shown(0, 0) == 0);
    screenshot_start(0, 0, 0, 0);
    int chunks;
    size_t size = capture(file, sizeof file, &chunks);
    CHECK(file_shows(size, 0, 0, 640, 480, FVB_RLE) && pixels[0] == 0);
}

// GUI mode: the composed screen, windows and all.
static void test_gui_mode(void)
{
    start_card(FC_MODE_GUI);
    uint8_t b[24];
    send(b, fc_create_window(b, sizeof b,
                             &(FcWindow){ .id = 1, .x = 50, .y = 60, .w = 200, .h = 100,
                                          .background = 5 }));
    flush();
    screenshot_start(0, 0, 0, 0);
    int chunks;
    size_t size = capture(file, sizeof file, &chunks);
    CHECK(file_shows(size, 0, 0, 640, 480, FVB_RLE));
    CHECK(pixels[60 * 640 + 50] == 5 && pixels[0] != 5);
}

// A start while a capture runs starts over; a mode switch drops it.
static void test_restart_and_mode_switch(void)
{
    start_card(FC_MODE_SINGLE);
    draw_noise();
    screenshot_start(0, 0, 0, 0);
    FcScreenshotChunk c = next_chunk();
    CHECK(!c.last && c.length == FC_SCREENSHOT_CHUNK_MAX && c.data[0] == 'F');
    next_chunk();
    screenshot_start(10, 10, 20, 20);
    int chunks;
    CHECK(file_shows(capture(file, sizeof file, &chunks), 10, 10, 20, 20, FVB_RAW));

    screenshot_start(0, 0, 0, 0);
    next_chunk();
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_320X240));
    CHECK(empty_last());
    // At the new size, the whole screen is the new size.
    screenshot_start(0, 0, 0, 0);
    size_t size = capture(file, sizeof file, &chunks);
    CHECK(file_shows(size, 0, 0, 320, 240, FVB_RLE));
}

// Next with no capture ever started.
static void test_next_without_start(void)
{
    start_card(FC_MODE_SINGLE);
    CHECK(empty_last());
    CHECK(empty_last());
}

// Terminal mode: start is dropped, next answers an empty last chunk.
static void test_terminal_mode(void)
{
    start_card(FC_MODE_TERMINAL);
    screenshot_start(0, 0, 0, 0);
    CHECK(empty_last());
}

// Input events keep flowing between chunks, in order.
static void test_input_between_chunks(void)
{
    start_card(FC_MODE_SINGLE);
    draw_noise();
    input_mouse_connected(true);
    screenshot_start(0, 0, 0, 0);
    flush();
    // Each send clocks out one byte unread, so read the stream after each.
    FcScreenshotChunk first = next_chunk();
    CHECK(!first.last && first.data[0] == 'F');
    input_mouse_report(0, 0, 0, 1);   // left press, while the host reads chunks
    uint8_t b[1];
    send(b, fc_screenshot_next(b, sizeof b));
    FcEvent ev[4];
    int n = events(ev, 4);
    CHECK(n == 2);
    CHECK(ev[0].type == FC_EV_MOUSE_BUTTON && ev[0].pressed);
    CHECK(ev[1].type == FC_EV_SCREENSHOT && !ev[1].screenshot.last
          && ev[1].screenshot.length == FC_SCREENSHOT_CHUNK_MAX);
    input_mouse_report(0, 0, 0, 0);
    input_mouse_connected(false);
}

int main(void)
{
    test_builders();
    test_parser();
    test_whole_screen_rle();
    test_whole_screen_raw();
    test_rectangles();
    test_double_buffer();
    test_gui_mode();
    test_restart_and_mode_switch();
    test_next_without_start();
    test_terminal_mode();
    test_input_between_chunks();
    comm_stop();
    output_stop();
    fb_free(&card);
    return check_exit_code();
}
