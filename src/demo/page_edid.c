// Monitor: what the monitor says about itself in its EDID, read once at
// power-on over DDC (output_edid): the fields decoded, as given (some
// monitors get them wrong), and the 128 raw bytes. A monitor that didn't
// answer gets a page saying so. 640x480, one buffer, drawn once.
#include "output/edid.h"
#include "output/output.h"

#include "gfx.h"
#include "pages.h"

#include <stdio.h>
#include <string.h>

enum {
    LABEL_X = 16,
    VALUE_X = 136,
    FIELDS_Y = 56,
    ROW_H = 20,
    VALUE_CHARS = 62,   // (640 - VALUE_X) / 8, IBM font
    HEX_Y = 340,
    HEX_ROW_H = 14,
};

static int field(Framebuffer *fb, int y, const char *label, const char *value)
{
    gfx_text(fb, LABEL_X, y, gfx_ibm(), C_SKY, label);
    gfx_text(fb, VALUE_X, y, gfx_ibm(), C_WHITE, value);
    return y + ROW_H;
}

// " (5:4)" for a common shape, else "".
static void ratio_suffix(char *out, size_t size, unsigned w, unsigned h)
{
    const char *name = edid_ratio_name(w, h);
    if (name == nullptr)
        out[0] = '\0';
    else
        snprintf(out, size, " (%s)", name);
}

// A list of modes, "640x480@60 800x600@60 ...", wrapped onto as many rows as
// it needs; "none" when empty.
static int mode_list(Framebuffer *fb, int y, const char *label, const EdidMode *modes,
                     const bool *interlaced, int count)
{
    char line[VALUE_CHARS + 1] = "";
    gfx_text(fb, LABEL_X, y, gfx_ibm(), C_SKY, label);
    if (count == 0)
        strcpy(line, "none");
    for (int i = 0; i < count; i++) {
        char mode[24];
        snprintf(mode, sizeof mode, "%ux%u@%u%s", modes[i].width, modes[i].height,
                 modes[i].refresh_hz, interlaced != nullptr && interlaced[i] ? "i" : "");
        if (strlen(line) + 1 + strlen(mode) > VALUE_CHARS) {
            gfx_text(fb, VALUE_X, y, gfx_ibm(), C_WHITE, line);
            y += ROW_H;
            line[0] = '\0';
        }
        if (line[0] != '\0')
            strcat(line, " ");
        strcat(line, mode);
    }
    gfx_text(fb, VALUE_X, y, gfx_ibm(), C_WHITE, line);
    return y + ROW_H;
}

static int draw_fields(Framebuffer *fb, const Edid *e)
{
    char text[96], shape[16];
    int y = FIELDS_Y;
    y = field(fb, y, "Name", e->name[0] != '\0' ? e->name : "(not given)");

    int n = snprintf(text, sizeof text, "%s, product %04Xh", e->maker, e->product);
    if (e->serial != 0)
        n += snprintf(text + n, sizeof text - (size_t)n, ", serial %lu", (unsigned long)e->serial);
    if (e->serial_text[0] != '\0')
        snprintf(text + n, sizeof text - (size_t)n, ", serial \"%s\"", e->serial_text);
    y = field(fb, y, "Maker", text);

    if (e->week == 255)
        snprintf(text, sizeof text, "model year %u", e->year);
    else if (e->week == 0)
        snprintf(text, sizeof text, "%u", e->year);
    else
        snprintf(text, sizeof text, "week %u of %u", e->week, e->year);
    y = field(fb, y, "Made", text);

    snprintf(text, sizeof text, "EDID %u.%u, %s input, %u extension block%s", e->version,
             e->revision, e->digital ? "digital" : "analog (VGA)", e->extensions,
             e->extensions == 1 ? "" : "s");
    y = field(fb, y, "Version", text);

    if (e->width_cm == 0 || e->height_cm == 0) {
        snprintf(text, sizeof text, "not given");
    } else {
        ratio_suffix(shape, sizeof shape, e->width_cm, e->height_cm);
        snprintf(text, sizeof text, "%u x %u cm%s", e->width_cm, e->height_cm, shape);
    }
    y = field(fb, y, "Screen", text);

    if (e->has_preferred) {
        ratio_suffix(shape, sizeof shape, e->preferred.width, e->preferred.height);
        snprintf(text, sizeof text, "%ux%u%s @ %u Hz%s, %lu.%02lu MHz", e->preferred.width,
                 e->preferred.height, e->preferred_interlaced ? "i" : "", e->preferred.refresh_hz,
                 shape, (unsigned long)(e->preferred_pixel_khz / 1000),
                 (unsigned long)(e->preferred_pixel_khz % 1000 / 10));
        y = field(fb, y, "Preferred", text);
        if (e->preferred_width_mm != 0 && e->preferred_height_mm != 0) {
            ratio_suffix(shape, sizeof shape, e->preferred_width_mm, e->preferred_height_mm);
            snprintf(text, sizeof text, "image %u x %u mm%s", e->preferred_width_mm,
                     e->preferred_height_mm, shape);
            y = field(fb, y, "", text);
        }
    } else {
        y = field(fb, y, "Preferred", "not given");
    }

    if (e->has_range) {
        n = snprintf(text, sizeof text, "%u-%u Hz, %u-%u kHz", e->v_min_hz, e->v_max_hz,
                     e->h_min_khz, e->h_max_khz);
        if (e->max_pixel_mhz != 0)
            snprintf(text + n, sizeof text - (size_t)n, ", up to %u MHz", e->max_pixel_mhz);
    } else {
        snprintf(text, sizeof text, "not given");
    }
    y = field(fb, y, "Range", text);

    EdidMode established[EDID_ESTABLISHED_COUNT];
    bool interlaced[EDID_ESTABLISHED_COUNT];
    int count = 0;
    for (int i = 0; i < EDID_ESTABLISHED_COUNT; i++) {
        if (e->established & (1u << i)) {
            established[count] = edid_established_mode(i);
            interlaced[count++] = edid_established_interlaced(i);
        }
    }
    y = mode_list(fb, y, "Established", established, interlaced, count);
    return mode_list(fb, y, "Standard", e->standard, nullptr, e->standard_count);
}

static void draw_hex(Framebuffer *fb, const uint8_t raw[EDID_SIZE])
{
    const Font *small = gfx_fortuna();
    gfx_text(fb, LABEL_X, HEX_Y - 18, gfx_ibm(), C_SKY, "Raw block 0, as read");
    for (int row = 0; row < EDID_SIZE / 16; row++) {
        char line[80];
        int n = snprintf(line, sizeof line, "%02X:", row * 16);
        for (int i = 0; i < 16; i++)
            n += snprintf(line + n, sizeof line - (size_t)n, " %02X", raw[row * 16 + i]);
        gfx_text(fb, LABEL_X, HEX_Y + row * HEX_ROW_H, small, C_WHITE, line);
    }
}

static void draw_no_answer(Framebuffer *fb)
{
    static const char *const lines[] = {
        "No EDID came over DDC (VGA pins 12 and 15) when the card started,",
        "or the block that came was broken (see the log).",
        "",
        "Usual reasons: a VGA cable without pin 12, a monitor older than",
        "EDID, a switch or adapter in between, or a monitor that was off",
        "or unplugged at power-on (EDID is read only then).",
        "",
        "The card works the same without it.",
    };
    gfx_text_center(fb, 120, gfx_vga(), C_ORANGE, "The monitor didn't answer");
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++)
        gfx_text(fb, 64, 170 + (int)i * ROW_H, gfx_ibm(), C_WHITE, lines[i]);
}

static void draw(Framebuffer *fb, uint32_t frame, bool full)
{
    (void)frame;
    if (!full)
        return;
    fb_clear(fb, C_BLACK);
    gfx_page_title(fb, "MONITOR", "EDID: what the monitor says about itself,",
                   "read at power-on over DDC (I2C address 0x50)");
    uint8_t raw[EDID_SIZE];
    if (!output_edid(raw)) {
        draw_no_answer(fb);
        return;
    }
    Edid e;
    edid_parse(raw, &e);
    draw_fields(fb, &e);
    draw_hex(fb, raw);
}

const DemoPage page_edid = { "EDID", FB_RES_640X480, false, draw, nullptr };
