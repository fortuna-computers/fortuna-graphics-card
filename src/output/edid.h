// EDID: what a monitor says about itself over DDC (I2C address 0x50). Only
// block 0, the 128 bytes every EDID 1.x has; extension blocks are counted,
// not read. Shared code: the output modules hand out the raw bytes
// (output_edid), this turns them into fields.
//
// Monitors get their EDID wrong now and then (the A1703-T on the bench
// reports a 16:9 screen size on a 5:4 panel), so each field is reported as
// given, with no guessing between them.
#pragma once

#include <stdint.h>

enum {
    EDID_SIZE = 128,
    EDID_MAX_STANDARD = 8,
    EDID_ESTABLISHED_COUNT = 17,   // modes named by bits in bytes 35-37
};

typedef struct {
    uint16_t width, height;
    uint16_t refresh_hz;
} EdidMode;

typedef struct {
    // Header.
    char maker[4];           // three-letter PNP id, e.g. "VIE"
    uint16_t product;
    uint32_t serial;         // 0 = not given
    uint8_t week;            // 1-54; 0 = not given, 255 = year is the model year
    uint16_t year;
    uint8_t version, revision;   // 1.3 etc.
    bool digital;            // input: digital (DVI/HDMI) or analog (VGA)
    uint8_t width_cm, height_cm; // 0 = not given (projectors, or unknown)
    uint8_t extensions;      // extension blocks after this one

    // Modes.
    uint32_t established;    // bit i = edid_established_mode(i) supported
    EdidMode standard[EDID_MAX_STANDARD];
    int standard_count;

    // Preferred mode: the first detailed timing, which the monitor's own panel uses.
    bool has_preferred;
    EdidMode preferred;
    uint32_t preferred_pixel_khz;
    bool preferred_interlaced;
    uint16_t preferred_width_mm, preferred_height_mm;   // 0 = not given

    // Range limits (descriptor 0xFD).
    bool has_range;
    uint8_t v_min_hz, v_max_hz;
    uint8_t h_min_khz, h_max_khz;
    uint16_t max_pixel_mhz;  // 0 = not given

    // Text descriptors, "" when absent.
    char name[14];           // 0xFC, e.g. "A1703-T"
    char serial_text[14];    // 0xFF
} Edid;

// Null when raw is a usable EDID block 0 (header 00 FF..FF 00, bytes summing
// to 0 mod 256); else what is wrong with it, for the log.
const char *edid_problem(const uint8_t raw[EDID_SIZE]);

// Decodes a block that edid_problem accepted.
void edid_parse(const uint8_t raw[EDID_SIZE], Edid *edid);

// The mode of established-timing bit i (0 = 720x400@70 ... 16 = 1152x870@75),
// interlaced for 1024x768@87.
EdidMode edid_established_mode(int i);
bool edid_established_interlaced(int i);

// The common screen shape within 3% of width:height ("4:3", "5:4", "16:9",
// "16:10", "3:2", "21:9"), or null.
const char *edid_ratio_name(unsigned width, unsigned height);
