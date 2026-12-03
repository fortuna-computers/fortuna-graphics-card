// Output for the test emulator: headless, nothing is shown; the test captures
// what the screen would show (the shown buffer with the FPS overlay and the mouse pointer on top)
// with output_test_save_png / output_test_save_hex.
// The capture is the framebuffer alone: pillar bars (16:9 monitor) are not in it.
// Single-threaded, so a mode switch happens at once, and each output_frame
// call is one VSync. The bell only counts its calls.
#include "output/output.h"
#include "output_test.h"

#include "output/aspect.h"

#include "framebuffer/band.h"
#include "framebuffer/corner_dots.h"
#include "framebuffer/box_overlay.h"
#include "framebuffer/fps.h"
#include "framebuffer/palette.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stb_image_write.h"

static Framebuffer *shown;
static uint32_t vsyncs;
static int bells;
static OutputAspect aspect = OUTPUT_ASPECT_4_3;

OutputAspect output_aspect(void)
{
    return aspect;
}

bool output_set_aspect(OutputAspect new_aspect)
{
    if (!output_aspect_allowed(new_aspect, shown))
        return false;
    aspect = new_aspect;
    return true;
}

uint8_t output_resolutions(void)
{
    return output_aspect_resolutions(aspect);
}

bool output_start(Framebuffer *fb)
{
    shown = fb;
    vsyncs = 0;
    bells = 0;
    return true;
}

bool output_set_mode(FbResolution resolution, bool double_buffer)
{
    return fb_set_mode(shown, resolution, double_buffer);
}

uint32_t output_vsync_count(void)
{
    return vsyncs;
}

// The whole frame is read at once (output_frame), so no beam unless a test
// plays one (output_test_set_scan_row).
static int scan_row = OUTPUT_NO_BEAM;

int output_scan_row(void)
{
    return scan_row;
}

void output_test_set_scan_row(int row)
{
    scan_row = row;
}

bool output_frame(void)
{
    vsyncs++;
    fb_vsync(shown);
    fb_fps_vsync(shown);
    return true;
}

void output_stop(void)
{
    shown = nullptr;
    scan_row = OUTPUT_NO_BEAM;
    aspect = OUTPUT_ASPECT_4_3;   // the next test starts like a fresh card
}

void output_bell(void)
{
    bells++;
}

int output_test_bell_count(void)
{
    return bells;
}

bool output_test_save_png(const char *path)
{
    int w = shown->width;
    int h = shown->height;
    uint8_t *rgb = malloc((size_t)w * (size_t)h * 3);
    if (rgb == nullptr) {
        fprintf(stderr, "output_test: out of memory writing %s\n", path);
        return false;
    }
    fb_screen_to_rgb(shown, fb_pointer_frame(shown), rgb, 3);
    bool ok = stbi_write_png(path, w, h, 3, rgb, w * 3) != 0;
    free(rgb);
    if (!ok)
        fprintf(stderr, "output_test: cannot write PNG %s\n", path);
    return ok;
}

bool output_test_save_hex(const char *path)
{
    FILE *file = fopen(path, "w");
    if (file == nullptr) {
        perror(path);
        return false;
    }
    const uint8_t *pixels = fb_shown(shown);
    FbPointerFrame pointer = fb_pointer_frame(shown);
    FbBandFrame band = fb_band_frame(shown);
    uint8_t row[FB_MAX_STRIDE];
    for (int y = 0; y < shown->height; y++) {
        memcpy(row, &pixels[y * shown->stride], (size_t)shown->stride);
        fb_band_overlay_row(shown, band, y, row);
        fb_box_overlay_row(shown, y, row);
        fb_fps_overlay_row(shown, y, row);
        fb_pointer_overlay_row(shown, pointer, y, row);
        fb_corner_dots_overlay_row(shown, y, row);
        for (int x = 0; x < shown->width; x++) {
            uint8_t byte = row[x / 2];
            fputc("0123456789abcdef"[x % 2 == 0 ? byte >> 4 : byte & 0x0F], file);
        }
        fputc('\n', file);
    }
    bool ok = fclose(file) == 0;
    if (!ok)
        perror(path);
    return ok;
}
