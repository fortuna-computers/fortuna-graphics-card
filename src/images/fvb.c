#include "fvb.h"

enum { MAX_RUN = 16 };

void fvb_write_header(const fvb_header *h, uint8_t out[FVB_HEADER_SIZE])
{
    out[0] = 'F';
    out[1] = 'B';
    out[2] = h->version;
    out[3] = (uint8_t)h->width;
    out[4] = (uint8_t)(h->width >> 8);
    out[5] = (uint8_t)h->height;
    out[6] = (uint8_t)(h->height >> 8);
    out[7] = h->transparent;
    out[8] = h->format;
}

bool fvb_parse_header(const uint8_t in[FVB_HEADER_SIZE], fvb_header *h)
{
    if (in[0] != 'F' || in[1] != 'B')
        return false;
    h->version     = in[2];
    h->width       = (uint16_t)(in[3] | in[4] << 8);
    h->height      = (uint16_t)(in[5] | in[6] << 8);
    h->transparent = in[7];
    h->format      = in[8];
    return h->version == FVB_VERSION
        && (h->format == FVB_RAW || h->format == FVB_RLE)
        && (h->transparent < 16 || h->transparent == FVB_NO_TRANSPARENCY);
}

size_t fvb_raw_size(uint16_t w, uint16_t h)
{
    return (size_t)(w + 1) / 2 * h;
}

void fvb_pack_raw(const uint8_t *pixels, uint16_t w, uint16_t h, uint8_t *out)
{
    for (uint16_t y = 0; y < h; y++) {
        const uint8_t *row = pixels + (size_t)y * w;
        for (uint16_t x = 0; x < w; x += 2) {
            uint8_t low = x + 1 < w ? row[x + 1] & 0x0F : 0;
            *out++ = (uint8_t)((row[x] & 0x0F) << 4 | low);
        }
    }
}

size_t fvb_encode_rle(const uint8_t *pixels, uint16_t w, uint16_t h, uint8_t *out)
{
    uint8_t *start = out;
    for (uint16_t y = 0; y < h; y++) {
        const uint8_t *row = pixels + (size_t)y * w;
        uint16_t x = 0;
        while (x < w) {
            uint8_t color = row[x] & 0x0F;
            int run = 1;
            while (run < MAX_RUN && x + run < w && (row[x + run] & 0x0F) == color)
                run++;
            *out++ = (uint8_t)((run - 1) << 4 | color);
            x = (uint16_t)(x + run);
        }
    }
    return (size_t)(out - start);
}

bool fvb_decode(const fvb_header *h, const uint8_t *data, size_t size, uint8_t *pixels)
{
    if (h->format == FVB_RAW) {
        if (size != fvb_raw_size(h->width, h->height))
            return false;
        for (uint16_t y = 0; y < h->height; y++) {
            const uint8_t *row = data + (size_t)y * ((h->width + 1) / 2);
            for (uint16_t x = 0; x < h->width; x++)
                *pixels++ = x % 2 == 0 ? row[x / 2] >> 4 : row[x / 2] & 0x0F;
        }
        return true;
    }
    if (h->format != FVB_RLE)
        return false;
    size_t at = 0;
    for (uint16_t y = 0; y < h->height; y++) {
        int x = 0;
        while (x < h->width) {
            if (at == size)
                return false;
            int run = (data[at] >> 4) + 1;
            if (x + run > h->width)
                return false;   // a run crossing into the next row
            for (int i = 0; i < run; i++)
                *pixels++ = data[at] & 0x0F;
            x += run;
            at++;
        }
    }
    return at == size;
}
