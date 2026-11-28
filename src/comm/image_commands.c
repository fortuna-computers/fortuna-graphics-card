#include "image_commands.h"

#include "bytes.h"
#include "images/images.h"

#include <stdio.h>
#include <string.h>

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)get_u16(p) | (uint32_t)get_u16(p + 2) << 16;
}

// ---- 0x10 upload, 0x12 delete -------------------------------------------------

void cmd_upload_image(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    images_upload_begin(get_u16(&params[0]), get_u32(&params[2]));
}

uint32_t cmd_upload_image_len(const uint8_t *params)
{
    return get_u32(&params[2]);
}

void cmd_upload_image_data(Framebuffer *fb, const uint8_t *data, size_t n)
{
    (void)fb;
    images_upload_data(data, n);
}

void cmd_upload_image_end(Framebuffer *fb)
{
    (void)fb;
    images_upload_end();
}

void cmd_delete_image(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    images_delete(get_u16(params));
}

// ---- 0x29 image, 0x2A advanced image -----------------------------------------

void cmd_image(Framebuffer *fb, const uint8_t *params)
{
    images_draw(fb, get_i16(&params[0]), get_i16(&params[2]), get_u16(&params[4]));
}

// Options byte bits (protocol.md § Framebuffer drawing).
enum {
    OPT_FLIP_H = 1 << 0,
    OPT_FLIP_V = 1 << 1,
    OPT_ROTATION_SHIFT = 2,   // two bits
    OPT_REGION = 1 << 4,
    OPT_RESERVED = 0xE0,
    REGION_LEN = 8,
};

// The advanced image waiting for its sub-region bytes.
static struct {
    int16_t x, y;
    uint16_t slot;
    uint8_t options;
    uint8_t region[REGION_LEN];
    size_t region_len;
} adv;

void cmd_image_advanced(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    adv.x = get_i16(&params[0]);
    adv.y = get_i16(&params[2]);
    adv.slot = get_u16(&params[4]);
    adv.options = params[6];
    adv.region_len = 0;
}

uint32_t cmd_image_advanced_len(const uint8_t *params)
{
    return params[6] & OPT_REGION ? REGION_LEN : 0;
}

void cmd_image_advanced_data(Framebuffer *fb, const uint8_t *data, size_t n)
{
    (void)fb;
    memcpy(&adv.region[adv.region_len], data, n);   // the dispatcher sends REGION_LEN in all
    adv.region_len += n;
}

void cmd_image_advanced_end(Framebuffer *fb)
{
    if (adv.options & OPT_RESERVED) {
        fprintf(stderr, "comm: advanced image with reserved option bits 0x%02X; not drawn\n",
                adv.options);
        return;
    }
    ImageOptions opt = {
        .flip_h = adv.options & OPT_FLIP_H,
        .flip_v = adv.options & OPT_FLIP_V,
        .rotation = (uint8_t)(adv.options >> OPT_ROTATION_SHIFT & 3),
        .region = adv.options & OPT_REGION,
    };
    if (opt.region) {
        opt.rx = get_u16(&adv.region[0]);
        opt.ry = get_u16(&adv.region[2]);
        opt.rw = get_u16(&adv.region[4]);
        opt.rh = get_u16(&adv.region[6]);
    }
    images_draw_ex(fb, adv.x, adv.y, adv.slot, &opt);
}

// ---- 0x2B raw pixels --------------------------------------------------------

// The raw-pixel rectangle being received, and where its next byte goes.
static struct {
    int16_t x, y;
    uint16_t width, height;
    int row;          // row of the next byte
    int col;          // byte index within that row
} raw;

static int raw_row_bytes(uint16_t width)
{
    return (width + 1) / 2;
}

void cmd_raw_pixels(Framebuffer *fb, const uint8_t *params)
{
    (void)fb;
    raw.x = get_i16(&params[0]);
    raw.y = get_i16(&params[2]);
    raw.width = get_u16(&params[4]);
    raw.height = get_u16(&params[6]);
    raw.row = 0;
    raw.col = 0;
}

uint32_t cmd_raw_pixels_len(const uint8_t *params)
{
    return (uint32_t)raw_row_bytes(get_u16(&params[4])) * get_u16(&params[6]);
}

// Each chunk is cut at row ends and drawn piece by piece; pieces that fall
// outside the int16 coordinate range are off-screen anyway.
void cmd_raw_pixels_data(Framebuffer *fb, const uint8_t *data, size_t n)
{
    int row_bytes = raw_row_bytes(raw.width);
    while (n > 0) {
        int take = row_bytes - raw.col < (int)n ? row_bytes - raw.col : (int)n;
        int first = 2 * raw.col;
        int pixels = 2 * take < raw.width - first ? 2 * take : raw.width - first;
        int x = raw.x + first, y = raw.y + raw.row;
        if (x <= INT16_MAX && y <= INT16_MAX)
            fb_draw_packed(fb, (int16_t)x, (int16_t)y, data, 0, pixels, 0xFF);
        data += take;
        n -= (size_t)take;
        raw.col += take;
        if (raw.col == row_bytes) {
            raw.col = 0;
            raw.row++;
        }
    }
}
