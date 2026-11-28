#include "fortuna_client.h"

#include <assert.h>

enum { IDLE = 0xFF, INFO_SIZE = 19, ECHO_SIZE = 2 };
static_assert(INFO_SIZE <= FC_EVENT_MAX_SIZE && ECHO_SIZE <= FC_EVENT_MAX_SIZE);

static int put_bytes(uint8_t *buf, size_t max, const uint8_t *bytes, size_t n)
{
    if (buf == nullptr || max < n)
        return -1;
    for (size_t i = 0; i < n; i++)
        buf[i] = bytes[i];
    return (int)n;
}

int fc_info(uint8_t *buf, size_t max)
{
    return put_bytes(buf, max, (const uint8_t[]){ 0x00 }, 1);
}

// Total size of an event from its first byte; 0 = type not supported.
static size_t event_size(uint8_t header)
{
    switch (header >> 5) {
    case FC_EV_INFO: return INFO_SIZE;
    case FC_EV_ECHO: return ECHO_SIZE;
    default:         return 0;
    }
}

static uint32_t get_u32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void decode(const uint8_t *e, FcEvent *out)
{
    out->type = (FcEventType)(e[0] >> 5);
    out->pressed = (e[0] & 0x10) != 0;
    out->modifiers = e[0] & 0x0F;
    switch (out->type) {
    case FC_EV_INFO:
        out->info = (FcInfo){
            .protocol_version = e[1],
            .mode = e[2] >> 4,
            .resolution = e[2] & 0x0F,
            .total_memory = get_u32(&e[3]),
            .available_memory = get_u32(&e[7]),
            .largest_free_block = get_u32(&e[11]),
            .resolutions_single = e[15],
            .resolutions_double = e[16],
            .keyboard_connected = (e[17] & 1) != 0,
            .mouse_connected = (e[17] & 2) != 0,
            .output_type = (e[17] >> 2) & 7,
            .max_spi_clock_mhz = e[18],
        };
        break;
    case FC_EV_ECHO:
        out->echo = e[1];
        break;
    default:
        break;
    }
}

void fc_parser_init(FcParser *p)
{
    p->len = 0;
}

bool fc_parser_feed(FcParser *p, uint8_t byte, FcEvent *out)
{
    if (p->len == 0) {
        if (byte == IDLE)
            return false;
        if (event_size(byte) == 0) {
            *out = (FcEvent){ .type = FC_EV_ERROR, .error_byte = byte };
            return true;
        }
    }
    p->buf[p->len++] = byte;
    if (p->len < event_size(p->buf[0]))
        return false;
    decode(p->buf, out);
    p->len = 0;
    return true;
}
