#include "reference.h"

#include "framebuffer/palette.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stb_image.h"
#include "stb_image_write.h"

// Report panels are scaled up so small test framebuffers are visible.
enum { REPORT_MIN_WIDTH = 256, REPORT_GAP = 4 };
static const uint32_t REPORT_BACKGROUND = 0x808080;
static const uint32_t REPORT_DIFF = 0xFF0000;

static void put_rgb(uint8_t *p, uint32_t rgb)
{
    p[0] = (uint8_t)(rgb >> 16);
    p[1] = (uint8_t)(rgb >> 8);
    p[2] = (uint8_t)rgb;
}

static uint32_t get_rgb(const uint8_t *p)
{
    return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
}

// Palette index of an RGB value, or -1 if it isn't in the palette.
static int palette_index(uint32_t rgb)
{
    for (int i = 0; i < 16; i++)
        if (fb_palette[i] == rgb)
            return i;
    return -1;
}

static uint32_t darken(uint32_t rgb)
{
    return (rgb >> 2) & 0x3F3F3F;
}

bool reference_save(const Framebuffer *fb, const char *png)
{
    uint8_t *rgb = malloc((size_t)fb->width * (size_t)fb->height * 3);
    if (rgb == nullptr) {
        fprintf(stderr, "reference: out of memory writing %s\n", png);
        return false;
    }
    for (int y = 0; y < fb->height; y++)
        for (int x = 0; x < fb->width; x++)
            put_rgb(&rgb[(y * fb->width + x) * 3], fb_palette[fb_get_pixel(fb, (int16_t)x, (int16_t)y)]);
    bool ok = stbi_write_png(png, fb->width, fb->height, 3, rgb, fb->width * 3) != 0;
    free(rgb);
    if (!ok)
        fprintf(stderr, "reference: cannot write %s\n", png);
    return ok;
}

// expected: RGB pixels of the reference, same size as fb.
static bool write_report(const Framebuffer *fb, const uint8_t *expected, const char *report_png)
{
    int w = fb->width, h = fb->height;
    int scale = w >= REPORT_MIN_WIDTH ? 1 : (REPORT_MIN_WIDTH + w - 1) / w;
    int panel_w = w * scale, panel_h = h * scale;
    int report_w = panel_w * 3 + REPORT_GAP * 2;
    uint8_t *rgb = malloc((size_t)report_w * (size_t)panel_h * 3);
    if (rgb == nullptr) {
        fprintf(stderr, "reference: out of memory writing %s\n", report_png);
        return false;
    }
    for (int i = 0; i < report_w * panel_h; i++)
        put_rgb(&rgb[i * 3], REPORT_BACKGROUND);

    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t want = get_rgb(&expected[(y * w + x) * 3]);
            uint32_t got = fb_palette[fb_get_pixel(fb, (int16_t)x, (int16_t)y)];
            uint32_t panels[3] = { want, want == got ? darken(got) : REPORT_DIFF, got };
            for (int p = 0; p < 3; p++)
                for (int sy = 0; sy < scale; sy++)
                    for (int sx = 0; sx < scale; sx++) {
                        int rx = p * (panel_w + REPORT_GAP) + x * scale + sx;
                        int ry = y * scale + sy;
                        put_rgb(&rgb[(ry * report_w + rx) * 3], panels[p]);
                    }
        }
    bool ok = stbi_write_png(report_png, report_w, panel_h, 3, rgb, report_w * 3) != 0;
    free(rgb);
    if (!ok)
        fprintf(stderr, "reference: cannot write %s\n", report_png);
    return ok;
}

bool reference_compare(const Framebuffer *fb, const char *expected_png, const char *report_png)
{
    int w, h, channels;
    uint8_t *expected = stbi_load(expected_png, &w, &h, &channels, 3);
    if (expected == nullptr) {
        fprintf(stderr, "reference: cannot read %s (%s); set FORTUNA_UPDATE_REFS=1 to create it\n",
                expected_png, stbi_failure_reason());
        return false;
    }

    bool ok = true;
    if (w != fb->width || h != fb->height) {
        fprintf(stderr, "reference: %s is %dx%d, framebuffer is %dx%d\n",
                expected_png, w, h, fb->width, fb->height);
        ok = false;
    }
    for (int i = 0; ok && i < w * h; i++)
        if (palette_index(get_rgb(&expected[i * 3])) < 0) {
            fprintf(stderr, "reference: %s pixel (%d, %d) has color #%06X, not in the palette\n",
                    expected_png, i % w, i / w, get_rgb(&expected[i * 3]));
            ok = false;
        }

    if (ok) {
        int differences = 0;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint32_t want = get_rgb(&expected[(y * w + x) * 3]);
                int got = fb_get_pixel(fb, (int16_t)x, (int16_t)y);
                if (fb_palette[got] != want) {
                    if (differences == 0)
                        fprintf(stderr, "reference: %s first difference at (%d, %d): expected %d, got %d\n",
                                expected_png, x, y, palette_index(want), got);
                    differences++;
                }
            }
        if (differences > 0) {
            fprintf(stderr, "reference: %s: %d pixels differ; report in %s\n",
                    expected_png, differences, report_png);
            write_report(fb, expected, report_png);
            ok = false;
        }
    }
    stbi_image_free(expected);
    return ok;
}

bool reference_match(const Framebuffer *fb, const char *name)
{
    char expected[512], report[512];
    snprintf(expected, sizeof expected, "%s/%s.png", FORTUNA_REFERENCE_DIR, name);
    snprintf(report, sizeof report, "%s.fail.png", name);

    const char *update = getenv("FORTUNA_UPDATE_REFS");
    if (update != nullptr && strcmp(update, "1") == 0) {
        printf("reference: updating %s\n", expected);
        return reference_save(fb, expected);
    }
    return reference_compare(fb, expected, report);
}
