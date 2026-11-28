// Output for the WebAssembly build: converts the framebuffer on screen to
// RGBA and hands it to the page, which draws it on <canvas id="screen">
// (stretched to 4:3 by the page's CSS, so 640x240 looks like the VGA).
// The browser drives the frame rate (requestAnimationFrame): each frame is
// one VSync, and output_frame does not wait. Single-threaded, so a mode
// switch happens at once.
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

static Framebuffer *shown;
static uint8_t *rgba;   // sized for the largest mode
static uint32_t vsyncs;

bool output_start(Framebuffer *fb)
{
    shown = fb;
    vsyncs = 0;
    rgba = malloc(640 * 480 * 4);
    if (rgba == nullptr) {
        fprintf(stderr, "output: out of memory for the RGBA buffer\n");
        return false;
    }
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

bool output_frame(void)
{
    vsyncs++;
    fb_vsync(shown);
    fb_shown_to_rgb(shown, rgba, 4);
    js_present(rgba, shown->width, shown->height);
    return true;
}

void output_stop(void)
{
    free(rgba);
    rgba = nullptr;
    shown = nullptr;
}
