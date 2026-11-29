// Output for the WebAssembly build: converts the framebuffer on screen to
// RGBA, with the mouse pointer on top, and hands it to the page, which draws it on <canvas id="screen">
// (stretched to 4:3 by the page's CSS, so 640x240 looks like the VGA).
// The browser drives the frame rate (requestAnimationFrame): each frame is
// one VSync, and output_frame does not wait. Single-threaded, so a mode
// switch happens at once. The bell is a WebAudio square wave; browsers only
// play sound after the user has interacted with the page.
#include "output/output.h"

#include "framebuffer/fps.h"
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

uint8_t output_resolutions(void)
{
    return (1u << FB_RES_COUNT) - 1;   // all of them, like the Pico 2
}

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

uint32_t output_time_us(void)
{
    return (uint32_t)(uint64_t)(emscripten_get_now() * 1000.0);
}

bool output_frame(void)
{
    vsyncs++;
    fb_vsync(shown);
    fb_fps_vsync(shown);
    fb_screen_to_rgb(shown, fb_pointer_frame(shown), rgba, 4);
    js_present(rgba, shown->width, shown->height);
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
