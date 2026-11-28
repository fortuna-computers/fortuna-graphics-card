#include "fvf.h"

static void put16(uint8_t *out, uint16_t v)
{
    out[0] = (uint8_t)v;
    out[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *out, uint32_t v)
{
    put16(out, (uint16_t)v);
    put16(out + 2, (uint16_t)(v >> 16));
}

static uint16_t get16(const uint8_t *in)
{
    return (uint16_t)(in[0] | in[1] << 8);
}

static uint32_t get32(const uint8_t *in)
{
    return get16(in) | (uint32_t)get16(in + 2) << 16;
}

void fvf_write_header(const fvf_header *h, uint8_t out[FVF_HEADER_SIZE])
{
    out[0] = 'F';
    out[1] = 'F';
    out[2] = h->version;
    out[3] = h->format;
    out[4] = h->char_width;
    out[5] = h->char_height;
    put16(out + 6, h->columns);
    out[8] = h->range_count;
    put32(out + 9, h->replacement);
}

bool fvf_parse_header(const uint8_t in[FVF_HEADER_SIZE], fvf_header *h)
{
    if (in[0] != 'F' || in[1] != 'F')
        return false;
    h->version     = in[2];
    h->format      = in[3];
    h->char_width  = in[4];
    h->char_height = in[5];
    h->columns     = get16(in + 6);
    h->range_count = in[8];
    h->replacement = get32(in + 9);
    return h->version == FVF_VERSION && h->format == FVF_UNCOMPRESSED
        && h->char_width > 0 && h->char_height > 0 && h->columns > 0
        && h->range_count > 0 && h->replacement <= FVF_MAX_CODE_POINT;
}

void fvf_write_range(const fvf_range *r, uint8_t out[FVF_RANGE_SIZE])
{
    put32(out, r->first);
    put16(out + 4, r->count);
}

bool fvf_parse_range(const uint8_t in[FVF_RANGE_SIZE], fvf_range *r)
{
    r->first = get32(in);
    r->count = get16(in + 4);
    return r->count > 0 && r->first <= FVF_MAX_CODE_POINT
        && FVF_MAX_CODE_POINT - r->first >= r->count - 1u;
}

size_t fvf_sheet_stride(const fvf_header *h)
{
    return ((size_t)h->columns * h->char_width + 7) / 8;
}

size_t fvf_sheet_size(const fvf_header *h, uint32_t char_count)
{
    size_t rows = (char_count + h->columns - 1) / h->columns;
    return rows * h->char_height * fvf_sheet_stride(h);
}
