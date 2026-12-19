#include "screenshot.h"

#include "bytes.h"
#include "events.h"
#include "images/fvb.h"

#include <stdio.h>

static_assert(3 + SCREENSHOT_CHUNK_DATA <= EVENT_MAX_SIZE, "a chunk event must fit an event");

enum { CHUNK_LAST = 0x40 };   // flags bit 6

// The capture in progress. The header goes out first, then the rows: row and
// col are the next pixel to encode, relative to the rectangle. Raw data goes
// out two pixels per byte, RLE one run per byte, so a chunk can end after
// any byte.
static struct {
    bool active;
    int x, y, w, h;
    uint8_t format;   // FVB_RAW or FVB_RLE
    uint8_t header[FVB_HEADER_SIZE];
    int header_sent;
    int row, col;
} cap;

void screenshot_reset(void)
{
    cap.active = false;
}

// A pixel of the buffer on screen (screen coordinates, inside it).
static uint8_t shown_pixel(const Framebuffer *fb, int x, int y)
{
    uint8_t byte = fb_shown(fb)[y * fb->stride + x / 2];
    return x % 2 == 0 ? byte >> 4 : byte & 0x0F;
}

// Pixels in the run starting at column col of the row (1-16, same color).
static int run_length(const Framebuffer *fb, int row, int col)
{
    int sx = cap.x + col, sy = cap.y + row;
    uint8_t color = shown_pixel(fb, sx, sy);
    int n = 1;
    while (n < 16 && col + n < cap.w && shown_pixel(fb, sx + n, sy) == color)
        n++;
    return n;
}

// RLE when it comes out smaller than raw, judged on the screen as it is now.
static uint8_t choose_format(const Framebuffer *fb)
{
    size_t raw = fvb_raw_size((uint16_t)cap.w, (uint16_t)cap.h);
    size_t rle = 0;
    for (int row = 0; row < cap.h && rle < raw; row++)
        for (int col = 0; col < cap.w; col += run_length(fb, row, col))
            rle++;
    return rle < raw ? FVB_RLE : FVB_RAW;
}

// Clips the rectangle to the screen; false when nothing is left.
static bool clip_to_screen(const Framebuffer *fb, uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    if (x == 0 && y == 0 && w == 0 && h == 0) {
        w = (uint16_t)fb->width;
        h = (uint16_t)fb->height;
    }
    if (x >= fb->width || y >= fb->height || w == 0 || h == 0)
        return false;
    cap.x = x;
    cap.y = y;
    cap.w = w < fb->width - x ? w : fb->width - x;
    cap.h = h < fb->height - y ? h : fb->height - y;
    return true;
}

// 0x03: x, y, width, height (16 bits each; all 0 = the whole screen).
// Restarts a capture already running.
void cmd_screenshot_start(Framebuffer *fb, const uint8_t *params)
{
    uint16_t x = get_u16(&params[0]), y = get_u16(&params[2]);
    uint16_t w = get_u16(&params[4]), h = get_u16(&params[6]);
    if (cap.active)
        fprintf(stderr, "comm: screenshot restarted, the previous one dropped\n");
    cap.active = false;
    if (!clip_to_screen(fb, x, y, w, h)) {
        fprintf(stderr, "comm: screenshot %ux%u at %u,%u is off the %dx%d screen: nothing to send\n",
                w, h, x, y, fb->width, fb->height);
        return;
    }
    cap.format = choose_format(fb);
    fvb_header header = {
        .version = FVB_VERSION,
        .width = (uint16_t)cap.w,
        .height = (uint16_t)cap.h,
        .transparent = FVB_NO_TRANSPARENCY,
        .format = cap.format,
    };
    fvb_write_header(&header, cap.header);
    cap.header_sent = 0;
    cap.row = 0;
    cap.col = 0;
    cap.active = true;
    printf("comm: screenshot %dx%d at %d,%d, %s\n", cap.w, cap.h, cap.x, cap.y,
           cap.format == FVB_RLE ? "RLE" : "raw");
}

// The next data byte of the rows; advances row and col.
static uint8_t next_row_byte(const Framebuffer *fb)
{
    int sx = cap.x + cap.col, sy = cap.y + cap.row;
    uint8_t byte;
    if (cap.format == FVB_RLE) {
        int n = run_length(fb, cap.row, cap.col);
        byte = (uint8_t)((n - 1) << 4 | shown_pixel(fb, sx, sy));
        cap.col += n;
    } else {
        byte = (uint8_t)(shown_pixel(fb, sx, sy) << 4);
        if (cap.col + 1 < cap.w)
            byte |= shown_pixel(fb, sx + 1, sy);
        cap.col += 2;
    }
    if (cap.col >= cap.w) {
        cap.col = 0;
        cap.row++;
    }
    return byte;
}

// 0x04: one chunk event, always; an empty last chunk when no capture runs.
// The rectangle is checked against the screen again, in case it changed size
// without a mode switch (it shouldn't).
void cmd_screenshot_next(Framebuffer *fb, const uint8_t *params)
{
    (void)params;
    uint8_t e[3 + SCREENSHOT_CHUNK_DATA];
    int len = 0;
    if (!cap.active) {
        fprintf(stderr, "comm: screenshot next without a capture: empty last chunk\n");
    } else if (cap.x + cap.w > fb->width || cap.y + cap.h > fb->height) {
        fprintf(stderr, "comm: screenshot dropped: the screen changed size\n");
        cap.active = false;
    } else {
        while (len < SCREENSHOT_CHUNK_DATA && cap.header_sent < FVB_HEADER_SIZE)
            e[3 + len++] = cap.header[cap.header_sent++];
        while (len < SCREENSHOT_CHUNK_DATA && cap.row < cap.h)
            e[3 + len++] = next_row_byte(fb);
        if (cap.row >= cap.h)
            cap.active = false;
    }
    e[0] = EVENT_SCREENSHOT;
    e[1] = cap.active ? 0 : CHUNK_LAST;
    e[2] = (uint8_t)len;
    event_push(e, (size_t)(3 + len));
}
