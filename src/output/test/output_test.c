// Output for the test emulator: headless, nothing is shown; the test captures
// the framebuffer with output_test_save_png / output_test_save_hex.
#include "output/output.h"
#include "output_test.h"

#include "framebuffer/palette.h"

#include <stdio.h>
#include <stdlib.h>

#include "stb_image_write.h"

static const Framebuffer *shown;

bool output_start(const Framebuffer *fb)
{
    shown = fb;
    return true;
}

bool output_frame(void)
{
    return true;
}

void output_stop(void)
{
    shown = nullptr;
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
    uint8_t *p = rgb;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t color = fb_palette[fb_get_pixel(shown, x, y)];
            *p++ = (uint8_t)(color >> 16);
            *p++ = (uint8_t)(color >> 8);
            *p++ = (uint8_t)color;
        }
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
    for (int y = 0; y < shown->height; y++) {
        for (int x = 0; x < shown->width; x++)
            fputc("0123456789abcdef"[fb_get_pixel(shown, x, y)], file);
        fputc('\n', file);
    }
    bool ok = fclose(file) == 0;
    if (!ok)
        perror(path);
    return ok;
}
