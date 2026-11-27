// Output for the WebAssembly build: converts the framebuffer to RGBA and
// hands it to the page, which draws it on <canvas id="screen">.
// The browser drives the frame rate (requestAnimationFrame), so
// output_frame does not wait.
#include "output/output.h"

#include "framebuffer/palette.h"

#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>

EM_JS(void, js_present, (const uint8_t *rgba, int width, int height), {
    const canvas = document.getElementById("screen");
    canvas.width = width;
    canvas.height = height;
    const pixels = new Uint8ClampedArray(HEAPU8.buffer, rgba, width * height * 4);
    canvas.getContext("2d").putImageData(new ImageData(pixels, width, height), 0, 0);
})

static const Framebuffer *shown;
static uint8_t *rgba;

bool output_start(const Framebuffer *fb)
{
    shown = fb;
    rgba = malloc((size_t)fb->width * (size_t)fb->height * 4);
    if (rgba == nullptr) {
        fprintf(stderr, "output: out of memory for %dx%d RGBA buffer\n", fb->width, fb->height);
        return false;
    }
    return true;
}

bool output_frame(void)
{
    uint8_t *p = rgba;
    for (int y = 0; y < shown->height; y++)
        for (int x = 0; x < shown->width; x++) {
            uint32_t color = fb_palette[fb_get_pixel(shown, x, y)];
            *p++ = (uint8_t)(color >> 16);
            *p++ = (uint8_t)(color >> 8);
            *p++ = (uint8_t)color;
            *p++ = 0xFF;
        }
    js_present(rgba, shown->width, shown->height);
    return true;
}

void output_stop(void)
{
    free(rgba);
    rgba = nullptr;
    shown = nullptr;
}
