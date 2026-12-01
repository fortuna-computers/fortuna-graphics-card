// EDID decoding (output/edid.h) with the block read from the bench monitor,
// an A1703-T, on 2026-12-01; its 16:9 screen size on a 5:4 panel is how the
// monitor really reports it. Also the emulators' made-up monitor, answering
// or not.
#include "check.h"

#include "output/aspect.h"
#include "output/edid.h"
#include "output/emulator/edid_emulator.h"
#include "output/output.h"

#include <string.h>

static const uint8_t a1703[EDID_SIZE] = {
    0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x59, 0x25, 0x00, 0x17, 0x01, 0x00, 0x00, 0x00,
    0x1e, 0x1e, 0x01, 0x03, 0x00, 0x25, 0x15, 0x78, 0x2a, 0x2d, 0x36, 0xa7, 0x54, 0x38, 0xae, 0x26,
    0x0d, 0x4f, 0x54, 0x21, 0x08, 0x00, 0x01, 0x40, 0x01, 0x40, 0x01, 0x40, 0x01, 0x40, 0x01, 0x40,
    0x01, 0x40, 0x01, 0x40, 0x01, 0x40, 0x30, 0x2a, 0x00, 0x98, 0x51, 0x00, 0x2a, 0x40, 0x30, 0x70,
    0x13, 0x00, 0xdd, 0x0c, 0x11, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0xff, 0x00, 0x30, 0x30, 0x0a,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x00, 0x00, 0x00, 0xfd, 0x00, 0x37,
    0x4b, 0x1e, 0x53, 0x0f, 0x00, 0x0a, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x00, 0x00, 0x00, 0xfc,
    0x00, 0x41, 0x31, 0x37, 0x30, 0x33, 0x2d, 0x54, 0x0a, 0x20, 0x20, 0x20, 0x20, 0x20, 0x00, 0xec,
};

static bool mode_is(EdidMode m, unsigned w, unsigned h, unsigned hz)
{
    return m.width == w && m.height == h && m.refresh_hz == hz;
}

static void test_bench_monitor(void)
{
    CHECK(edid_problem(a1703) == nullptr);
    Edid e;
    edid_parse(a1703, &e);
    CHECK(strcmp(e.maker, "VIE") == 0);
    CHECK(e.product == 0x1700);
    CHECK(e.serial == 1);
    CHECK(e.week == 30 && e.year == 2020);
    CHECK(e.version == 1 && e.revision == 3);
    CHECK(!e.digital);
    CHECK(e.width_cm == 37 && e.height_cm == 21);
    CHECK(e.extensions == 0);
    CHECK(strcmp(e.name, "A1703-T") == 0);
    CHECK(strcmp(e.serial_text, "00") == 0);

    // 640x480@60, 800x600@60, 1024x768@60.
    CHECK(e.established == (1u << 2 | 1u << 7 | 1u << 12));
    CHECK(mode_is(edid_established_mode(2), 640, 480, 60));
    CHECK(mode_is(edid_established_mode(12), 1024, 768, 60));
    CHECK(edid_established_interlaced(11) && !edid_established_interlaced(12));
    CHECK(e.standard_count == 0);   // all eight slots are 01 40, no mode

    CHECK(e.has_preferred);
    CHECK(mode_is(e.preferred, 1280, 1024, 60));
    CHECK(e.preferred_pixel_khz == 108000);
    CHECK(!e.preferred_interlaced);
    CHECK(e.preferred_width_mm == 477 && e.preferred_height_mm == 268);

    CHECK(e.has_range);
    CHECK(e.v_min_hz == 55 && e.v_max_hz == 75);
    CHECK(e.h_min_khz == 30 && e.h_max_khz == 83);
    CHECK(e.max_pixel_mhz == 150);
}

static void test_bad_blocks(void)
{
    uint8_t raw[EDID_SIZE];
    memcpy(raw, a1703, EDID_SIZE);
    raw[100] ^= 1;
    CHECK(edid_problem(raw) != nullptr && strstr(edid_problem(raw), "checksum") != nullptr);

    memcpy(raw, a1703, EDID_SIZE);
    raw[0] = 0xFF;   // the header broken, the checksum kept right
    raw[127] = (uint8_t)(raw[127] - 0xFF);
    CHECK(edid_problem(raw) != nullptr && strstr(edid_problem(raw), "header") != nullptr);

    memset(raw, 0xFF, EDID_SIZE);   // nobody drives SDA: all ones
    CHECK(edid_problem(raw) != nullptr);
}

static void test_standard_modes(void)
{
    uint8_t raw[EDID_SIZE];
    memcpy(raw, a1703, EDID_SIZE);
    // 1280x1024@75 (5:4), 1440x900@60 (16:10), 1920x1080@60 (16:9), then 01 01.
    const uint8_t slots[] = { 0x81, 0x8F, 0x95, 0x00, 0xD1, 0xC0, 0x01, 0x01 };
    memcpy(&raw[38], slots, sizeof slots);
    Edid e;
    edid_parse(raw, &e);
    CHECK(e.standard_count == 3);
    CHECK(mode_is(e.standard[0], 1280, 1024, 75));
    CHECK(mode_is(e.standard[1], 1440, 900, 60));
    CHECK(mode_is(e.standard[2], 1920, 1080, 60));
}

static void test_ratio_names(void)
{
    CHECK(strcmp(edid_ratio_name(33, 27), "5:4") == 0);     // the A1703-T, measured
    CHECK(strcmp(edid_ratio_name(37, 21), "16:9") == 0);    // what it reports
    CHECK(strcmp(edid_ratio_name(1280, 1024), "5:4") == 0);
    CHECK(strcmp(edid_ratio_name(32, 24), "4:3") == 0);
    CHECK(strcmp(edid_ratio_name(1440, 900), "16:10") == 0);
    CHECK(strcmp(edid_ratio_name(477, 268), "16:9") == 0);
    CHECK(edid_ratio_name(1, 1) == nullptr);
    CHECK(edid_ratio_name(0, 21) == nullptr && edid_ratio_name(37, 0) == nullptr);
}

// Auto (task 14.2): the preferred mode's shape, the screen size without one.
static void test_auto_aspect(void)
{
    Edid e;
    OutputAspect a;
    edid_parse(a1703, &e);
    CHECK(output_aspect_from_edid(&e, &a) && a == OUTPUT_ASPECT_4_3);   // 1280x1024, not 37x21 cm
    e.preferred = (EdidMode){ 1440, 900, 60 };                          // 16:10 counts as 16:9
    CHECK(output_aspect_from_edid(&e, &a) && a == OUTPUT_ASPECT_16_9);
    e.preferred = (EdidMode){ 1366, 768, 60 };
    CHECK(output_aspect_from_edid(&e, &a) && a == OUTPUT_ASPECT_16_9);
    e.preferred = (EdidMode){ 1024, 768, 60 };
    CHECK(output_aspect_from_edid(&e, &a) && a == OUTPUT_ASPECT_4_3);
    e.has_preferred = false;                                            // the size: 37x21 cm
    CHECK(output_aspect_from_edid(&e, &a) && a == OUTPUT_ASPECT_16_9);
    e.width_cm = 0;
    CHECK(!output_aspect_from_edid(&e, &a));
}

static void test_emulator_monitor(void)
{
    uint8_t raw[EDID_SIZE];
    CHECK(output_edid(raw));
    CHECK(edid_problem(raw) == nullptr);
    Edid e;
    edid_parse(raw, &e);
    CHECK(strcmp(e.maker, "FTN") == 0);
    CHECK(strcmp(e.name, "Fortuna Emu") == 0);
    CHECK(strcmp(e.serial_text, "EMULATOR") == 0);
    CHECK(e.week == 48 && e.year == 2026);
    CHECK(e.width_cm == 32 && e.height_cm == 24);
    CHECK(e.has_preferred && mode_is(e.preferred, 640, 480, 60));
    CHECK(e.established == 1u << 2);
    CHECK(e.has_range && e.v_min_hz == 50 && e.v_max_hz == 75);

    edid_emulator_set_answers(false);
    memset(raw, 0x5A, EDID_SIZE);
    CHECK(!output_edid(raw));
    CHECK(raw[0] == 0x5A);   // left alone
    edid_emulator_set_answers(true);
    CHECK(output_edid(raw));
}

int main(void)
{
    test_bench_monitor();
    test_bad_blocks();
    test_standard_modes();
    test_ratio_names();
    test_auto_aspect();
    test_emulator_monitor();
    return check_exit_code();
}
