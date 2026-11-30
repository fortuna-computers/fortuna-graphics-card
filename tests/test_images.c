// Images (task 8) end to end: FVB upload into slots (raw and RLE, streamed
// through the receive queue), delete, the 1024-slot limit, rejected uploads
// that must keep the command stream in sync, slot memory in the info query,
// the mode switch emptying the slots, image drawing with transparency and
// clipping, the advanced image (flips, rotations, sub-region) and raw pixels.
// Also fb_draw_packed against a pixel-by-pixel copy, and the builders' bytes.
#include "check.h"

#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm_test.h"
#include "fortuna_client.h"
#include "framebuffer/framebuffer.h"
#include "images/fvb.h"
#include "images/images.h"
#include "output/output.h"

#include <stdlib.h>
#include <string.h>

static Framebuffer card;       // drawn by the commands (640x480)
static Framebuffer expected;   // drawn pixel by pixel here

// In chunks well under the receive queue, as a host watching busy would.
static void send(const uint8_t *bytes, int len)
{
    CHECK(len > 0);
    for (int sent = 0; sent < len; sent += 1000) {
        int n = len - sent < 1000 ? len - sent : 1000;
        comm_test_transfer(bytes + sent, nullptr, (size_t)n);
    }
}

static void reset(void)
{
    CHECK(comm_init(&card));   // also empties every slot
    fb_clear(&card, 0);
    fb_clear(&expected, 0);
}

static bool same(void)
{
    return memcmp(card.pixels, expected.pixels, (size_t)card.stride * (size_t)card.height) == 0;
}

static bool bytes_are(const uint8_t *buf, int len, const uint8_t *want, int want_len)
{
    return len == want_len && memcmp(buf, want, (size_t)want_len) == 0;
}

// ---- Test images: pixel indices, one per byte ------------------------------

enum { IW = 5, IH = 3 };
// Asymmetric, so every flip and rotation looks different; color 0 is the
// transparent one in the tests that use transparency.
static const uint8_t picture[IH][IW] = {
    { 1, 2, 3, 4, 5 },
    { 6, 0, 7, 0, 8 },
    { 9, 10, 11, 12, 0 },
};

// Builds an FVB file of w x h pixels (raw or RLE); returns its size.
static size_t make_fvb(uint8_t *out, const uint8_t *pixels, uint16_t w, uint16_t h,
                       uint8_t transparent, uint8_t format)
{
    fvb_header hd = { .version = FVB_VERSION, .width = w, .height = h,
                      .transparent = transparent, .format = format };
    fvb_write_header(&hd, out);
    if (format == FVB_RAW) {
        fvb_pack_raw(pixels, w, h, out + FVB_HEADER_SIZE);
        return FVB_HEADER_SIZE + fvb_raw_size(w, h);
    }
    return FVB_HEADER_SIZE + fvb_encode_rle(pixels, w, h, out + FVB_HEADER_SIZE);
}

static void upload(uint16_t slot, const uint8_t *fvb, size_t size)
{
    size_t max = 7 + size;
    uint8_t *b = malloc(max);
    send(b, fc_upload_image(b, max, slot, fvb, (uint32_t)size));
    free(b);
}

static void upload_picture(uint16_t slot, uint8_t transparent, uint8_t format)
{
    uint8_t fvb[64];
    upload(slot, fvb, make_fvb(fvb, &picture[0][0], IW, IH, transparent, format));
}

static void draw(uint16_t slot, int16_t x, int16_t y)
{
    uint8_t b[16];
    send(b, fc_image(b, sizeof b, x, y, slot));
}

// The picture drawn into `expected` the plain way.
static void expect_picture(int x, int y, int transparent)
{
    for (int r = 0; r < IH; r++)
        for (int c = 0; c < IW; c++)
            if (picture[r][c] != transparent)
                fb_set_pixel(&expected, (int16_t)(x + c), (int16_t)(y + r), picture[r][c]);
}

// A command after a rejected upload must still run: the stream is in sync.
static bool still_in_sync(void)
{
    uint8_t b[8];
    send(b, fc_pixel(b, sizeof b, 0, 0, 15));
    bool ok = fb_get_pixel(&card, 0, 0) == 15;
    fb_set_pixel(&card, 0, 0, 0);
    return ok;
}

static bool slot_draws_nothing(uint16_t slot)
{
    fb_clear(&card, 0);
    draw(slot, 10, 10);
    fb_clear(&expected, 0);
    return same();
}

// ---- Info query --------------------------------------------------------------

static FcInfo info_now(void)
{
    uint8_t b[1];
    send(b, fc_info(b, sizeof b));
    uint8_t tx[FC_EVENT_MAX_SIZE], rx[FC_EVENT_MAX_SIZE];
    memset(tx, 0xFF, sizeof tx);
    comm_test_transfer(tx, rx, sizeof tx);
    FcParser p;
    fc_parser_init(&p);
    FcEvent e = { 0 };
    for (size_t i = 0; i < sizeof rx; i++)
        if (fc_parser_feed(&p, rx[i], &e))
            break;
    CHECK(e.type == FC_EV_INFO);
    return e.info;
}

// Free memory with no fragmentation (the tests that do not fragment on
// purpose): available and largest block agree.
static uint32_t available_memory(void)
{
    FcInfo info = info_now();
    CHECK(info.available_memory == info.largest_free_block);
    return info.available_memory;
}

// ---- Builders ----------------------------------------------------------------

static void test_builder_bytes(void)
{
    uint8_t b[32];
    const uint8_t file[] = { 0xAA, 0xBB };
    CHECK(bytes_are(b, fc_upload_image(b, sizeof b, 0x0102, file, 2),
                    (const uint8_t[]){ 0x10, 2, 1, 2, 0, 0, 0, 0xAA, 0xBB }, 9));
    CHECK(bytes_are(b, fc_delete_image(b, sizeof b, 1023),
                    (const uint8_t[]){ 0x12, 0xFF, 0x03 }, 3));
    CHECK(bytes_are(b, fc_defragment(b, sizeof b), (const uint8_t[]){ 0xF4 }, 1));
    CHECK(bytes_are(b, fc_image(b, sizeof b, -1, 2, 7),
                    (const uint8_t[]){ 0x29, 0xFF, 0xFF, 2, 0, 7, 0 }, 7));
    FcImageOptions plain = { .flip_h = true, .rotation = FC_ROTATE_270 };
    CHECK(bytes_are(b, fc_image_advanced(b, sizeof b, 1, 2, 3, &plain),
                    (const uint8_t[]){ 0x2A, 1, 0, 2, 0, 3, 0, 0x0D }, 8));
    FcImageOptions sub = { .flip_v = true, .rotation = FC_ROTATE_90, .region = true,
                           .rx = 1, .ry = 2, .rw = 0x0300, .rh = 4 };
    CHECK(bytes_are(b, fc_image_advanced(b, sizeof b, 0, 0, 0, &sub),
                    (const uint8_t[]){ 0x2A, 0, 0, 0, 0, 0, 0, 0x16, 1, 0, 2, 0, 0, 3, 4, 0 }, 16));
    const uint8_t px[] = { 0x12, 0x30, 0x45, 0x60 };
    CHECK(bytes_are(b, fc_raw_pixels(b, sizeof b, 3, -2, 3, 2, px),
                    (const uint8_t[]){ 0x2B, 3, 0, 0xFE, 0xFF, 3, 0, 2, 0, 0x12, 0x30, 0x45, 0x60 }, 13));
    // Too small a buffer, missing data.
    CHECK(fc_upload_image(b, 8, 0, file, 2) == -1);
    CHECK(fc_upload_image(b, sizeof b, 0, nullptr, 2) == -1);
    CHECK(fc_upload_image(b, sizeof b, 0, nullptr, 0) == 7);
    CHECK(fc_image_advanced(b, 15, 0, 0, 0, &sub) == -1);
    CHECK(fc_image_advanced(b, sizeof b, 0, 0, 0, nullptr) == -1);
    CHECK(fc_raw_pixels(b, 12, 0, 0, 3, 2, px) == -1);
    CHECK(fc_raw_pixels(b, sizeof b, 0, 0, 0, 100, nullptr) == 9);
}

// ---- fb_draw_packed ------------------------------------------------------------

// Every alignment of source and destination, both edges, with and without a
// transparent color, against fb_set_pixel one pixel at a time.
static void test_draw_packed(void)
{
    Framebuffer a = {}, b = {};
    CHECK(fb_init(&a, 11, 2));
    CHECK(fb_init(&b, 11, 2));
    uint8_t src[4] = { 0x12, 0x34, 0x56, 0x70 };   // pixels 1..7, then 0
    for (int transparent = 0; transparent < 2; transparent++) {
        uint8_t t = transparent ? 3 : 255;
        for (int x = -9; x <= 12; x++)
            for (int first = 0; first < 4; first++)
                for (int count = 0; count <= 8 - first; count++) {
                    fb_clear(&a, 9);
                    fb_clear(&b, 9);
                    fb_draw_packed(&a, (int16_t)x, 1, src, first, count, t);
                    for (int i = 0; i < count; i++) {
                        int p = first + i;
                        uint8_t c = p % 2 == 0 ? src[p / 2] >> 4 : src[p / 2] & 0x0F;
                        if (c != t)
                            fb_set_pixel(&b, (int16_t)(x + i), 1, c);
                    }
                    CHECK(memcmp(a.pixels, b.pixels, (size_t)a.stride * 2) == 0);
                }
    }
    fb_clear(&a, 9);
    fb_draw_packed(&a, 0, -1, src, 0, 8, 255);   // rows off-screen draw nothing
    fb_draw_packed(&a, 0, 2, src, 0, 8, 255);
    CHECK(fb_get_pixel(&a, 0, 0) == 9 && fb_get_pixel(&a, 0, 1) == 9);
    fb_free(&a);
    fb_free(&b);
}

// ---- Upload and draw -----------------------------------------------------------

static void test_raw_and_rle_draw_the_same(void)
{
    for (uint8_t format = FVB_RAW; format <= FVB_RLE; format++) {
        reset();
        upload_picture(5, FVB_NO_TRANSPARENCY, format);
        draw(5, 3, 2);
        expect_picture(3, 2, -1);
        CHECK(same());
        // Odd x: the copy can't go byte by byte.
        draw(5, 20, 7);
        expect_picture(20, 7, -1);
        CHECK(same());
    }
}

static void test_transparency(void)
{
    reset();
    fb_clear(&card, 13);
    fb_clear(&expected, 13);
    upload_picture(0, 0, FVB_RLE);
    draw(0, 1, 1);
    expect_picture(1, 1, 0);
    CHECK(same());
}

static void test_clipping(void)
{
    reset();
    upload_picture(1, FVB_NO_TRANSPARENCY, FVB_RAW);
    const int16_t spots[][2] = { { -2, -1 }, { -3, 100 }, { 637, 478 }, { 636, 0 },
                                 { -5, 0 }, { 640, 0 }, { 0, 480 }, { -32768, -32768 },
                                 { 32767, 32767 } };
    for (size_t i = 0; i < sizeof spots / sizeof spots[0]; i++) {
        draw(1, spots[i][0], spots[i][1]);
        expect_picture(spots[i][0], spots[i][1], -1);
    }
    CHECK(same());
}

static void test_split_upload(void)
{
    reset();
    uint8_t fvb[64], cmd[80];
    size_t size = make_fvb(fvb, &picture[0][0], IW, IH, FVB_NO_TRANSPARENCY, FVB_RLE);
    int n = fc_upload_image(cmd, sizeof cmd, 2, fvb, (uint32_t)size);
    for (int i = 0; i < n; i++)
        comm_test_transfer(&cmd[i], nullptr, 1);
    draw(2, 0, 0);
    expect_picture(0, 0, -1);
    CHECK(same());
}

// A file larger than the 8 KB receive queue streams through it.
static void test_large_upload(void)
{
    reset();
    enum { W = 301, H = 100 };   // 15 KB raw, odd width
    static uint8_t pixels[W * H];
    for (int i = 0; i < W * H; i++)
        pixels[i] = (uint8_t)((i / 7 + i / W) % 16);
    static uint8_t fvb[FVB_HEADER_SIZE + W * H];
    for (uint8_t format = FVB_RAW; format <= FVB_RLE; format++) {
        reset();
        upload(9, fvb, make_fvb(fvb, pixels, W, H, FVB_NO_TRANSPARENCY, format));
        draw(9, 11, 13);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
                fb_set_pixel(&expected, (int16_t)(11 + x), (int16_t)(13 + y), pixels[y * W + x]);
        CHECK(same());
    }
}

// ---- Slots -------------------------------------------------------------------------

static void test_occupied_slot_rejected(void)
{
    reset();
    upload_picture(4, FVB_NO_TRANSPARENCY, FVB_RAW);
    static const uint8_t other[IW * IH] = { 0 };   // all black
    uint8_t fvb[64];
    upload(4, fvb, make_fvb(fvb, other, IW, IH, FVB_NO_TRANSPARENCY, FVB_RAW));
    CHECK(still_in_sync());
    draw(4, 0, 0);
    expect_picture(0, 0, -1);   // the first image is still there
    CHECK(same());

    uint8_t b[4];
    send(b, fc_delete_image(b, sizeof b, 4));
    CHECK(slot_draws_nothing(4));
    send(b, fc_delete_image(b, sizeof b, 4));   // deleting an empty slot is harmless
    send(b, fc_delete_image(b, sizeof b, 5000));
    CHECK(still_in_sync());
    upload(4, fvb, make_fvb(fvb, other, IW, IH, FVB_NO_TRANSPARENCY, FVB_RAW));
    fb_clear(&card, 3);
    draw(4, 0, 0);
    fb_clear(&expected, 3);
    fb_fill_rect(&expected, 0, 0, IW, IH, 0);
    CHECK(same());
}

static void test_slot_range(void)
{
    reset();
    upload_picture(IMAGE_SLOTS - 1, FVB_NO_TRANSPARENCY, FVB_RAW);
    upload_picture(IMAGE_SLOTS, FVB_NO_TRANSPARENCY, FVB_RAW);
    upload_picture(0xFFFF, FVB_NO_TRANSPARENCY, FVB_RAW);
    CHECK(still_in_sync());
    CHECK(slot_draws_nothing(IMAGE_SLOTS));
    CHECK(slot_draws_nothing(0xFFFF));
    CHECK(slot_draws_nothing(0));
    draw(IMAGE_SLOTS - 1, 0, 0);
    expect_picture(0, 0, -1);
    CHECK(same());
}

static void test_memory_in_info(void)
{
    reset();
    uint32_t free_at_start = available_memory();
    CHECK(free_at_start == FORTUNA_SLOT_BUDGET);
    upload_picture(3, FVB_NO_TRANSPARENCY, FVB_RLE);
    uint32_t after = available_memory();
    CHECK(after < free_at_start && free_at_start - after >= fvb_raw_size(IW, IH));
    uint8_t b[4];
    send(b, fc_delete_image(b, sizeof b, 3));
    CHECK(available_memory() == free_at_start);
}

// An image bigger than the free memory is drained and rejected; a smaller
// one still fits afterwards.
static void test_upload_too_big(void)
{
    reset();
    enum { W = 1000, H = 1000 };
    size_t size = FVB_HEADER_SIZE + fvb_raw_size(W, H);
    uint8_t *fvb = calloc(size, 1);
    fvb_header hd = { .version = FVB_VERSION, .width = W, .height = H,
                      .transparent = FVB_NO_TRANSPARENCY, .format = FVB_RAW };
    fvb_write_header(&hd, fvb);
    upload(6, fvb, size);
    free(fvb);
    CHECK(still_in_sync());
    CHECK(slot_draws_nothing(6));
    CHECK(available_memory() == FORTUNA_SLOT_BUDGET);
    upload_picture(6, FVB_NO_TRANSPARENCY, FVB_RAW);
    draw(6, 0, 0);
    expect_picture(0, 0, -1);
    CHECK(same());
}

// 0xF4: after a block in the middle is freed, the free memory is split;
// defragmenting joins it, and the images that moved still draw the same.
static void test_defragment(void)
{
    reset();
    upload_picture(1, FVB_NO_TRANSPARENCY, FVB_RAW);
    upload_picture(2, FVB_NO_TRANSPARENCY, FVB_RAW);
    upload_picture(3, 0, FVB_RLE);
    uint8_t b[8];
    send(b, fc_delete_image(b, sizeof b, 2));
    FcInfo split = info_now();
    CHECK(split.largest_free_block < split.available_memory);

    // Busy goes up before the work and down after it (the next run).
    send(b, fc_defragment(b, sizeof b));
    CHECK(comm_busy());
    FcInfo joined = info_now();
    CHECK(!comm_busy());
    CHECK(joined.largest_free_block == joined.available_memory);
    CHECK(joined.available_memory >= split.available_memory);
    CHECK(still_in_sync());

    draw(1, 0, 0);
    draw(3, 10, 0);
    expect_picture(0, 0, -1);
    expect_picture(10, 0, 0);
    CHECK(same());

    // Slot 2 is empty and can be used again; nothing else is disturbed.
    CHECK(slot_draws_nothing(2));
    upload_picture(2, FVB_NO_TRANSPARENCY, FVB_RAW);
    draw(2, 20, 0);
    expect_picture(20, 0, -1);
    CHECK(same());

    // With nothing uploaded, or nothing to move, it changes nothing.
    reset();
    send(b, fc_defragment(b, sizeof b));
    CHECK(available_memory() == FORTUNA_SLOT_BUDGET);
}

static void test_mode_switch_empties_slots(void)
{
    reset();
    upload_picture(8, FVB_NO_TRANSPARENCY, FVB_RAW);
    uint8_t b[2];
    send(b, fc_mode_switch(b, sizeof b, FC_MODE_SINGLE, FC_RESOLUTION_640X480));
    CHECK(slot_draws_nothing(8));
    CHECK(available_memory() == FORTUNA_SLOT_BUDGET);
    upload_picture(8, FVB_NO_TRANSPARENCY, FVB_RAW);   // not "in use" any more
    draw(8, 0, 0);
    expect_picture(0, 0, -1);
    CHECK(same());
}

// ---- Bad files: rejected, slot empty, stream in sync ----------------------------

static void expect_rejected(const uint8_t *fvb, size_t size)
{
    reset();
    upload(7, fvb, size);
    CHECK(still_in_sync());
    CHECK(slot_draws_nothing(7));
    CHECK(available_memory() == FORTUNA_SLOT_BUDGET);
}

static void test_bad_files(void)
{
    uint8_t good[64];
    size_t raw = make_fvb(good, &picture[0][0], IW, IH, FVB_NO_TRANSPARENCY, FVB_RAW);
    uint8_t bad[80];

    memcpy(bad, good, raw);
    bad[0] = 'X';                     // magic
    expect_rejected(bad, raw);
    memcpy(bad, good, raw);
    bad[2] = 2;                       // version
    expect_rejected(bad, raw);
    memcpy(bad, good, raw);
    bad[7] = 16;                      // transparent color
    expect_rejected(bad, raw);
    memcpy(bad, good, raw);
    bad[8] = 2;                       // format
    expect_rejected(bad, raw);
    memcpy(bad, good, raw);
    bad[3] = bad[4] = 0;              // width 0
    expect_rejected(bad, raw);
    expect_rejected(good, raw - 1);   // raw data one byte short
    memcpy(bad, good, raw);
    bad[raw] = 0;
    expect_rejected(bad, raw + 1);    // one byte too many
    expect_rejected(good, 5);         // shorter than the header
    expect_rejected(good, 0);

    size_t rle = make_fvb(good, &picture[0][0], IW, IH, FVB_NO_TRANSPARENCY, FVB_RLE);
    expect_rejected(good, rle - 1);   // last run missing
    memcpy(bad, good, rle);
    bad[rle] = 0x01;
    expect_rejected(bad, rle + 1);    // a run after the last pixel
    memcpy(bad, good, FVB_HEADER_SIZE);
    bad[FVB_HEADER_SIZE] = 0x51;      // 6 pixels in a 5-pixel row
    expect_rejected(bad, FVB_HEADER_SIZE + 1);
}

// ---- Advanced image ---------------------------------------------------------------

// The oracle works forwards on whole arrays (cut, flip, then rotate), the
// card backwards from each screen pixel, so they share no code.
enum { MAXD = 8 };
typedef struct {
    int w, h;
    uint8_t px[MAXD][MAXD];
} Grid;

static Grid transform(Grid g, const FcImageOptions *o)
{
    if (o->region) {
        Grid cut = { 0 };
        for (int y = 0; y < g.h; y++)
            for (int x = 0; x < g.w; x++)
                if (x >= o->rx && x < o->rx + o->rw && y >= o->ry && y < o->ry + o->rh) {
                    cut.px[y - o->ry][x - o->rx] = g.px[y][x];
                    cut.w = x - o->rx + 1 > cut.w ? x - o->rx + 1 : cut.w;
                    cut.h = y - o->ry + 1 > cut.h ? y - o->ry + 1 : cut.h;
                }
        g = cut;
    }
    Grid f = g;
    for (int y = 0; y < g.h; y++)
        for (int x = 0; x < g.w; x++)
            f.px[o->flip_v ? g.h - 1 - y : y][o->flip_h ? g.w - 1 - x : x] = g.px[y][x];
    for (int r = 0; r < (int)o->rotation; r++) {
        Grid t = { .w = f.h, .h = f.w };
        for (int y = 0; y < f.h; y++)
            for (int x = 0; x < f.w; x++)
                t.px[x][f.h - 1 - y] = f.px[y][x];   // clockwise
        f = t;
    }
    return f;
}

static Grid picture_grid(void)
{
    Grid g = { .w = IW, .h = IH };
    for (int y = 0; y < IH; y++)
        for (int x = 0; x < IW; x++)
            g.px[y][x] = picture[y][x];
    return g;
}

static void check_advanced(const FcImageOptions *o, int16_t x, int16_t y, int transparent)
{
    fb_clear(&card, 14);
    fb_clear(&expected, 14);
    uint8_t b[16];
    send(b, fc_image_advanced(b, sizeof b, x, y, 0, o));
    Grid g = transform(picture_grid(), o);
    for (int r = 0; r < g.h; r++)
        for (int c = 0; c < g.w; c++)
            if (g.px[r][c] != transparent)
                fb_set_pixel(&expected, (int16_t)(x + c), (int16_t)(y + r), g.px[r][c]);
    CHECK(same());
}

static void test_advanced_flips_and_rotations(void)
{
    for (int transparent = 0; transparent < 2; transparent++) {
        reset();
        upload_picture(0, transparent ? 0 : FVB_NO_TRANSPARENCY, FVB_RAW);
        for (int bits = 0; bits < 16; bits++) {
            FcImageOptions o = { .flip_h = bits & 1, .flip_v = bits & 2,
                                 .rotation = (FcRotation)(bits >> 2) };
            check_advanced(&o, 7, 4, transparent ? 0 : -1);
            check_advanced(&o, -2, -1, transparent ? 0 : -1);   // clipped
            check_advanced(&o, 637, 477, transparent ? 0 : -1);
            o.region = true;
            o.rx = 1, o.ry = 1, o.rw = 3, o.rh = 2;
            check_advanced(&o, 3, 3, transparent ? 0 : -1);
        }
    }
}

static void test_advanced_region_clipped_to_image(void)
{
    reset();
    upload_picture(0, FVB_NO_TRANSPARENCY, FVB_RAW);
    const uint16_t regions[][4] = {
        { 3, 1, 10, 10 },          // past the right and bottom edges
        { 0, 0, 0xFFFF, 0xFFFF },  // the whole image and more
        { 4, 2, 1, 1 },            // last pixel
    };
    for (size_t i = 0; i < sizeof regions / sizeof regions[0]; i++) {
        FcImageOptions o = { .rotation = FC_ROTATE_90, .flip_h = true, .region = true,
                             .rx = regions[i][0], .ry = regions[i][1],
                             .rw = regions[i][2], .rh = regions[i][3] };
        check_advanced(&o, 10, 10, -1);
    }
    // Outside the image, or empty: nothing drawn.
    const uint16_t empty[][4] = { { 5, 0, 3, 3 }, { 0, 3, 3, 3 }, { 0, 0, 0, 3 },
                                  { 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF } };
    for (size_t i = 0; i < sizeof empty / sizeof empty[0]; i++) {
        FcImageOptions o = { .region = true, .rx = empty[i][0], .ry = empty[i][1],
                             .rw = empty[i][2], .rh = empty[i][3] };
        fb_clear(&card, 0);
        fb_clear(&expected, 0);
        uint8_t b[16];
        send(b, fc_image_advanced(b, sizeof b, 0, 0, 0, &o));
        CHECK(same());
    }
}

// Reserved option bits: nothing drawn, but the region bytes are still read.
static void test_advanced_reserved_bits(void)
{
    reset();
    upload_picture(0, FVB_NO_TRANSPARENCY, FVB_RAW);
    const uint8_t cmd[] = { 0x2A, 0, 0, 0, 0, 0, 0, 0x30, 0, 0, 0, 0, 2, 0, 2, 0 };
    comm_test_transfer(cmd, nullptr, sizeof cmd);
    CHECK(still_in_sync());
    CHECK(same());
}

// ---- Raw pixels --------------------------------------------------------------------

static void test_raw_pixels(void)
{
    enum { W = 7, H = 4, ROW = (W + 1) / 2 };
    uint8_t packed[ROW * H];
    for (int i = 0; i < ROW * H; i++)
        packed[i] = (uint8_t)(i * 0x37 + 0x10);
    const int16_t spots[][2] = { { 0, 0 }, { 5, 3 }, { -3, -2 }, { 636, 478 }, { 32767, 0 },
                                 { -32768, 10 } };
    for (size_t s = 0; s < sizeof spots / sizeof spots[0]; s++) {
        reset();
        fb_clear(&card, 2);
        fb_clear(&expected, 2);
        int16_t x = spots[s][0], y = spots[s][1];
        uint8_t cmd[64];
        int n = fc_raw_pixels(cmd, sizeof cmd, x, y, W, H, packed);
        // Byte by byte: rows get cut at every possible place.
        for (int i = 0; i < n; i++)
            comm_test_transfer(&cmd[i], nullptr, 1);
        for (int r = 0; r < H; r++)
            for (int c = 0; c < W; c++) {
                uint8_t byte = packed[r * ROW + c / 2];
                // Raw pixels have no transparency: color 0 is drawn too.
                fb_set_pixel(&expected, (int16_t)(x + c), (int16_t)(y + r),
                             c % 2 == 0 ? byte >> 4 : byte & 0x0F);
            }
        CHECK(same());
        CHECK(still_in_sync());
    }
    // An empty rectangle carries no data.
    reset();
    uint8_t cmd[16];
    send(cmd, fc_raw_pixels(cmd, sizeof cmd, 0, 0, 0, 500, nullptr));
    send(cmd, fc_raw_pixels(cmd, sizeof cmd, 0, 0, 500, 0, nullptr));
    CHECK(still_in_sync());
    CHECK(same());
}

// A resync in the middle of an upload fails it: the slot stays empty, and
// the commands after the pulse run.
static void test_upload_cut_by_resync(void)
{
    reset();
    uint8_t fvb[64];
    size_t size = make_fvb(fvb, &picture[0][0], IW, IH, FVB_NO_TRANSPARENCY, FVB_RAW);
    uint8_t b[80];
    int len = fc_upload_image(b, sizeof b, 3, fvb, (uint32_t)size);
    send(b, len - 2);   // the header and most pixels, not the last two bytes
    comm_resync();
    CHECK(slot_draws_nothing(3));
    CHECK(still_in_sync());
}

int main(void)
{
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(fb_init(&expected, 640, 480));
    CHECK(output_start(&card));

    test_builder_bytes();
    test_draw_packed();
    test_raw_and_rle_draw_the_same();
    test_transparency();
    test_clipping();
    test_split_upload();
    test_large_upload();
    test_occupied_slot_rejected();
    test_slot_range();
    test_memory_in_info();
    test_upload_too_big();
    test_defragment();
    test_mode_switch_empties_slots();
    test_bad_files();
    test_advanced_flips_and_rotations();
    test_advanced_region_clipped_to_image();
    test_advanced_reserved_bits();
    test_raw_pixels();
    test_upload_cut_by_resync();

    comm_stop();
    output_stop();
    fb_free(&card);
    fb_free(&expected);
    return check_exit_code();
}
