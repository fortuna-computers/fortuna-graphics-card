// Output for the WebAssembly build: converts the framebuffer on screen to
// RGBA, with the mouse pointer on top, and hands it to the page, which draws it on <canvas id="screen">
// (stretched by the page's CSS to the monitor's shape, 4:3 or 16:9, so 640x240 looks like
// the VGA). On a 16:9 monitor a 4:3 resolution gets black bars on the canvas, left and
// right; the page takes them off the mouse position (Module.screenPad).
// The browser drives the frame rate (requestAnimationFrame): each frame is
// one VSync, and output_frame does not wait. Single-threaded, so a mode
// switch happens at once. The bell is a WebAudio square wave; browsers only
// play sound after the user has interacted with the page.
#include "output/output.h"

#include "output/aspect.h"

#include "framebuffer/fps.h"
#include "framebuffer/palette.h"

#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>

// pad: black columns on each side (pillar bars), in framebuffer pixels.
EM_JS(void, js_present, (const uint8_t *rgba, int width, int height, int pad, bool wide), {
    const canvas = document.getElementById("screen");
    if (canvas.width !== width + 2 * pad || canvas.height !== height) {
        canvas.width = width + 2 * pad;   // also clears it to transparent black
        canvas.height = height;
    }
    canvas.style.aspectRatio = wide ? "16 / 9" : "4 / 3";
    Module.screenPad = pad;
    const pixels = new Uint8ClampedArray(HEAPU8.buffer, rgba, width * height * 4);
    canvas.getContext("2d").putImageData(new ImageData(pixels, width, height), pad, 0);
})

// Restarts the beep if one is playing. The AudioContext is made on first use.
EM_JS(void, js_bell, (int hz, int ms), {
    if (!Module.bellContext)
        Module.bellContext = new AudioContext();
    const ctx = Module.bellContext;
    if (Module.bellOscillator)
        Module.bellOscillator.stop();
    const osc = ctx.createOscillator();
    const gain = ctx.createGain();
    osc.type = "square";
    osc.frequency.value = hz;
    gain.gain.value = 0.1;
    osc.connect(gain).connect(ctx.destination);
    osc.start();
    osc.stop(ctx.currentTime + ms / 1000);
    Module.bellOscillator = osc;
})

enum { BELL_HZ = 880, BELL_MS = 100 };

static Framebuffer *shown;
static uint8_t *rgba;   // sized for the largest mode
static uint32_t vsyncs;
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
    rgba = malloc(FB_MAX_WIDTH * FB_MAX_HEIGHT * 4);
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

// The whole frame is read at once (output_frame): never in the middle of it.
int output_scan_row(void)
{
    return OUTPUT_NO_BEAM;
}

bool output_frame(void)
{
    vsyncs++;
    fb_vsync(shown);
    fb_fps_vsync(shown);
    fb_screen_to_rgb(shown, fb_pointer_frame(shown), rgba, 4);
    bool pillar = aspect == OUTPUT_ASPECT_16_9 && !output_resolution_is_wide(shown->resolution);
    int pad = pillar ? shown->width * OUTPUT_PILLAR / OUTPUT_SCREEN_WIDTH_4_3 : 0;
    js_present(rgba, shown->width, shown->height, pad, aspect == OUTPUT_ASPECT_16_9);
    return true;
}

void output_stop(void)
{
    free(rgba);
    rgba = nullptr;
    shown = nullptr;
}

// Exported for the page's Bell button.
EMSCRIPTEN_KEEPALIVE void output_bell(void)
{
    js_bell(BELL_HZ, BELL_MS);
}
