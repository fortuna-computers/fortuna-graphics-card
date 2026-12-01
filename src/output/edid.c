// EDID 1.x block 0 decoding (VESA E-EDID, release A rev. 2): byte offsets
// as in the standard's tables.
#include "output/edid.h"

#include <stdlib.h>
#include <string.h>

static const uint8_t header[8] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };

// Established timings I and II (bytes 35-36, high bit first) and the
// manufacturer's one (byte 37 bit 7).
static const EdidMode established[EDID_ESTABLISHED_COUNT] = {
    { 720, 400, 70 },  { 720, 400, 88 },  { 640, 480, 60 },   { 640, 480, 67 },
    { 640, 480, 72 },  { 640, 480, 75 },  { 800, 600, 56 },   { 800, 600, 60 },
    { 800, 600, 72 },  { 800, 600, 75 },  { 832, 624, 75 },   { 1024, 768, 87 },
    { 1024, 768, 60 }, { 1024, 768, 70 }, { 1024, 768, 75 },  { 1280, 1024, 75 },
    { 1152, 870, 75 },
};
enum { ESTABLISHED_INTERLACED = 11 };

enum {
    DESCRIPTORS = 54,       // four 18-byte blocks
    DESCRIPTOR_SIZE = 18,
    TAG_SERIAL = 0xFF,
    TAG_RANGE = 0xFD,
    TAG_NAME = 0xFC,
};

const char *edid_problem(const uint8_t raw[EDID_SIZE])
{
    if (memcmp(raw, header, sizeof header) != 0)
        return "no EDID header (00 FF FF FF FF FF FF 00)";
    uint8_t sum = 0;
    for (int i = 0; i < EDID_SIZE; i++)
        sum = (uint8_t)(sum + raw[i]);
    if (sum != 0)
        return "checksum wrong";
    return nullptr;
}

EdidMode edid_established_mode(int i)
{
    return i >= 0 && i < EDID_ESTABLISHED_COUNT ? established[i] : (EdidMode){ 0 };
}

bool edid_established_interlaced(int i)
{
    return i == ESTABLISHED_INTERLACED;
}

// Standard timing (2 bytes): width / 8 - 31, then aspect (2 bits) and
// refresh - 60. 01 01 marks an unused slot; a first byte of 0 or 1 (width
// 248 or 256) is no real mode either, and some monitors fill with 01 40.
static bool standard_mode(const uint8_t b[2], uint8_t revision, EdidMode *mode)
{
    if (b[0] <= 0x01)
        return false;
    unsigned w = (b[0] + 31u) * 8;
    unsigned h;
    switch (b[1] >> 6) {
    case 0: h = revision >= 3 ? w * 10 / 16 : w; break;   // 16:10 (1:1 before 1.3)
    case 1: h = w * 3 / 4; break;
    case 2: h = w * 4 / 5; break;
    default: h = w * 9 / 16; break;
    }
    *mode = (EdidMode){ (uint16_t)w, (uint16_t)h, (uint16_t)((b[1] & 0x3F) + 60) };
    return true;
}

// Descriptor text: up to 13 characters, ended by a newline, padded with spaces.
static void descriptor_text(const uint8_t *d, char out[14])
{
    int n = 0;
    for (int i = 5; i < DESCRIPTOR_SIZE && d[i] != '\n'; i++)
        out[n++] = (d[i] >= 0x20 && d[i] < 0x7F) ? (char)d[i] : '?';
    while (n > 0 && out[n - 1] == ' ')
        n--;
    out[n] = '\0';
}

static void detailed_timing(const uint8_t *d, Edid *edid)
{
    unsigned h_active = d[2] | (d[4] >> 4) << 8;
    unsigned h_blank = d[3] | (d[4] & 0x0F) << 8;
    unsigned v_active = d[5] | (d[7] >> 4) << 8;
    unsigned v_blank = d[6] | (d[7] & 0x0F) << 8;
    uint32_t pixel_khz = (uint32_t)(d[0] | d[1] << 8) * 10;
    uint32_t total = (h_active + h_blank) * (v_active + v_blank);
    edid->has_preferred = true;
    edid->preferred = (EdidMode){
        (uint16_t)h_active, (uint16_t)v_active,
        (uint16_t)(total > 0 ? (pixel_khz * 1000 + total / 2) / total : 0),
    };
    edid->preferred_pixel_khz = pixel_khz;
    edid->preferred_interlaced = d[17] & 0x80;
    edid->preferred_width_mm = (uint16_t)(d[12] | (d[14] >> 4) << 8);
    edid->preferred_height_mm = (uint16_t)(d[13] | (d[14] & 0x0F) << 8);
}

static void descriptor(const uint8_t *d, bool first, Edid *edid)
{
    if (d[0] != 0 || d[1] != 0) {   // a detailed timing
        if (first)
            detailed_timing(d, edid);
        return;
    }
    switch (d[3]) {
    case TAG_NAME: descriptor_text(d, edid->name); break;
    case TAG_SERIAL: descriptor_text(d, edid->serial_text); break;
    case TAG_RANGE:
        edid->has_range = true;
        edid->v_min_hz = d[5];
        edid->v_max_hz = d[6];
        edid->h_min_khz = d[7];
        edid->h_max_khz = d[8];
        edid->max_pixel_mhz = (uint16_t)(d[9] * 10);
        break;
    default: break;
    }
}

void edid_parse(const uint8_t raw[EDID_SIZE], Edid *edid)
{
    *edid = (Edid){ 0 };
    uint16_t id = (uint16_t)(raw[8] << 8 | raw[9]);   // three 5-bit letters, 1 = 'A'
    for (int i = 0; i < 3; i++) {
        unsigned letter = (id >> (10 - 5 * i)) & 0x1F;
        edid->maker[i] = letter >= 1 && letter <= 26 ? (char)('A' + letter - 1) : '?';
    }
    edid->product = (uint16_t)(raw[10] | raw[11] << 8);
    edid->serial = (uint32_t)raw[12] | (uint32_t)raw[13] << 8 | (uint32_t)raw[14] << 16 |
                   (uint32_t)raw[15] << 24;
    edid->week = raw[16];
    edid->year = (uint16_t)(1990 + raw[17]);
    edid->version = raw[18];
    edid->revision = raw[19];
    edid->digital = raw[20] & 0x80;
    edid->width_cm = raw[21];
    edid->height_cm = raw[22];
    edid->extensions = raw[126];

    for (int i = 0; i < EDID_ESTABLISHED_COUNT; i++)   // byte 35 bit 7 is mode 0
        if (raw[35 + i / 8] & (0x80 >> (i % 8)))
            edid->established |= 1u << i;
    for (int i = 0; i < EDID_MAX_STANDARD; i++) {
        EdidMode mode;
        if (standard_mode(&raw[38 + 2 * i], edid->revision, &mode))
            edid->standard[edid->standard_count++] = mode;
    }
    for (int i = 0; i < 4; i++)
        descriptor(&raw[DESCRIPTORS + i * DESCRIPTOR_SIZE], i == 0, edid);
}

const char *edid_ratio_name(unsigned width, unsigned height)
{
    static const struct {
        unsigned w, h;
        const char *name;
    } ratios[] = {
        { 4, 3, "4:3" }, { 5, 4, "5:4" }, { 16, 9, "16:9" },
        { 16, 10, "16:10" }, { 3, 2, "3:2" }, { 21, 9, "21:9" },
    };
    if (width == 0 || height == 0)
        return nullptr;
    // |width/height - w/h| < 3% of w/h, in integers: |width*h - w*height| * 100 < 3 * w*height.
    for (size_t i = 0; i < sizeof ratios / sizeof ratios[0]; i++) {
        long long w = ratios[i].w, h = ratios[i].h;
        long long diff = llabs((long long)width * h - w * (long long)height);
        if (diff * 100 < 3 * w * (long long)height)
            return ratios[i].name;
    }
    return nullptr;
}
