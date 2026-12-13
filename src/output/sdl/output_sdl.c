// Output for the visual emulator: an SDL3 window at scale 2 (or the scale
// given to output_sdl_configure), resizable with the aspect ratio kept. Presents in step with the monitor (no tearing); on
// a ~60 Hz monitor that sets the pace, otherwise its own 60 Hz timer does. Runs on the main
// thread (Core 1); each output_frame is one VSync. Every mode is shown on the
// VGA's screen, 640x480 on a 4:3 monitor or 848x480 on a 16:9 one: 640x240
// and 320x240 pixels come out taller (and wider). On 16:9 the 4:3
// resolutions are pillarboxed (black bars left and right).
//
// A mode switch or aspect change asked for by the Core 0 thread is carried
// out here, between two frames, while that thread waits. An aspect change
// keeps the window's height and changes its width.
//
// The mouse pointer is drawn on top of the framebuffer (fb_screen_to_rgb).
//
// Unless turned off (--sharp), the picture is softened horizontally like a
// VGA monitor's: the DAC and cable can't change the level instantly, so each
// pixel bleeds a little into its left and right neighbors. Rows stay crisp.
//
// Ctrl+Shift+F11 saves the shown framebuffer (no pointer) as a PNG at its
// own resolution: fortuna-YYYYMMDD-HHMMSS.png in the screenshot directory.
//
// The bell is a square wave through SDL audio; with no audio device the
// emulator runs silent (logged once at start).
#include "output/output.h"
#include "output_sdl.h"

#include "output/aspect.h"

#include "framebuffer/fps.h"
#include "framebuffer/palette.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>

#include "stb_image_write.h"

enum { SCREEN_HEIGHT = OUTPUT_SCREEN_HEIGHT };
// The soft picture has two samples per screen pixel, so a [1 2 1] blur
// spreads an edge over half a pixel: fuzzy, still readable.
enum { SOFT_PER_PIXEL = 2, SOFT_MAX_WIDTH = OUTPUT_SCREEN_WIDTH_16_9 * SOFT_PER_PIXEL };
static const Uint64 FRAME_NS = SDL_NS_PER_SECOND / 60;

static Framebuffer *shown;
static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;   // framebuffer size; soft_width() wide when soft
static uint8_t *rgba;          // framebuffer converted to RGBA, sized for the largest mode
static uint8_t *soft_rgba;     // rgba blurred for the texture, soft_width() x 480; null if sharp
static SDL_AtomicInt aspect;  // OutputAspect, 0 = 4:3; written by the main thread while Core 0 waits
static Uint64 next_frame_ns;
static bool paced_by_display;  // vsync on a ~60 Hz monitor: no timer needed
static SDL_AtomicInt vsyncs;

static float window_scale = OUTPUT_SDL_DEFAULT_SCALE;
static bool soft = true;
static const char *screenshot_dir = ".";

enum { BELL_RATE = 48000, BELL_HZ = 880, BELL_MS = 100 };
static SDL_AudioStream *bell_stream;   // null without audio
static float bell_wave[BELL_RATE * BELL_MS / 1000];

// Mode switch or aspect change handed from Core 0 to the frame loop.
static SDL_Mutex *mode_lock;
static SDL_Condition *mode_done;
static struct {
    bool pending;
    bool is_aspect;        // an aspect change, not a mode switch
    FbResolution resolution;
    bool double_buffer;
    OutputAspect aspect;
    bool ok;
} mode_request;
static bool stopping;   // no more frames: a waiting mode switch fails

static int screen_width(void)
{
    return output_screen_width(output_aspect());
}

// Width, in screen pixels, of the picture: the whole screen, or the 4:3 part
// between the pillar bars.
static int picture_width(void)
{
    bool pillar = output_aspect() == OUTPUT_ASPECT_16_9 && !output_resolution_is_wide(shown->resolution);
    return pillar ? OUTPUT_SCREEN_WIDTH_4_3 : screen_width();
}

static int soft_width(void)
{
    return picture_width() * SOFT_PER_PIXEL;
}

void output_sdl_picture(SDL_FRect *rect)
{
    int width = picture_width();
    *rect = (SDL_FRect){ (float)(screen_width() - width) / 2, 0, (float)width, SCREEN_HEIGHT };
}

static bool create_texture(void)
{
    SDL_DestroyTexture(texture);
    int width = soft ? soft_width() : shown->width;
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                width, shown->height);
    if (texture == nullptr) {
        fprintf(stderr, "output: cannot create %dx%d texture: %s\n", width, shown->height,
                SDL_GetError());
        return false;
    }
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    return true;
}

// Without vsync, a window on X11 with no compositor tears: the new image
// replaces the old one in the middle of the monitor's scan.
static void start_vsync(void)
{
    paced_by_display = false;
    if (!SDL_SetRenderVSync(renderer, 1)) {
        fprintf(stderr, "output: no vsync, the window may tear: %s\n", SDL_GetError());
        return;
    }
    const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    float hz = mode != nullptr ? mode->refresh_rate : 0.0f;
    paced_by_display = hz > 58.0f && hz < 62.0f;
    printf("output: vsync on, monitor %.2f Hz, %s\n", (double)hz,
           paced_by_display ? "frames paced by the monitor" : "frames paced by a 60 Hz timer");
}

OutputAspect output_aspect(void)
{
    return (OutputAspect)SDL_GetAtomicInt(&aspect);
}

uint8_t output_resolutions(void)
{
    return output_aspect_resolutions(output_aspect());
}

static void start_bell(void)
{
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        fprintf(stderr, "output: no audio, the bell is silent: %s\n", SDL_GetError());
        return;
    }
    const SDL_AudioSpec spec = { .format = SDL_AUDIO_F32, .channels = 1, .freq = BELL_RATE };
    bell_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr,
                                            nullptr);
    if (bell_stream == nullptr) {
        fprintf(stderr, "output: no audio device, the bell is silent: %s\n", SDL_GetError());
        return;
    }
    int half_period = BELL_RATE / BELL_HZ / 2;
    for (int i = 0; i < (int)SDL_arraysize(bell_wave); i++)
        bell_wave[i] = (i / half_period) % 2 == 0 ? 0.1f : -0.1f;
    SDL_ResumeAudioStreamDevice(bell_stream);
}

// Audio streams lock themselves, so the Core 0 thread may ring it.
void output_bell(void)
{
    if (bell_stream == nullptr)
        return;
    SDL_ClearAudioStream(bell_stream);   // a beep in progress starts over
    SDL_PutAudioStreamData(bell_stream, bell_wave, sizeof bell_wave);
}

void output_sdl_configure(float scale, bool sharp, const char *dir)
{
    window_scale = scale;
    soft = !sharp;
    screenshot_dir = dir;
}

bool output_start(Framebuffer *fb)
{
    shown = fb;
    stopping = false;
    SDL_SetAtomicInt(&vsyncs, 0);
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "output: SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    int width = (int)SDL_roundf((float)screen_width() * window_scale);
    int height = (int)SDL_roundf(SCREEN_HEIGHT * window_scale);
    if (!SDL_CreateWindowAndRenderer("Fortuna", width, height, SDL_WINDOW_RESIZABLE, &window,
                                     &renderer)) {
        fprintf(stderr, "output: cannot create %dx%d window: %s\n", width, height,
                SDL_GetError());
        output_stop();
        return false;
    }
    SDL_SetRenderLogicalPresentation(renderer, screen_width(), SCREEN_HEIGHT,
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
    start_vsync();
    start_bell();
    mode_lock = SDL_CreateMutex();
    mode_done = SDL_CreateCondition();
    rgba = malloc(FB_MAX_WIDTH * FB_MAX_HEIGHT * 4);
    if (soft)
        soft_rgba = malloc(SOFT_MAX_WIDTH * SCREEN_HEIGHT * 4);
    if (mode_lock == nullptr || mode_done == nullptr || rgba == nullptr ||
        (soft && soft_rgba == nullptr)) {
        fprintf(stderr, "output: out of memory starting the output\n");
        output_stop();
        return false;
    }
    if (!create_texture()) {
        output_stop();
        return false;
    }
    next_frame_ns = SDL_GetTicksNS();
    return true;
}

// Core 0: hands a request to the frame loop and waits for it.
static bool request(bool is_aspect, FbResolution resolution, bool double_buffer,
                    OutputAspect new_aspect)
{
    SDL_LockMutex(mode_lock);
    mode_request.pending = !stopping;
    mode_request.is_aspect = is_aspect;
    mode_request.resolution = resolution;
    mode_request.double_buffer = double_buffer;
    mode_request.aspect = new_aspect;
    mode_request.ok = false;
    while (mode_request.pending)
        SDL_WaitCondition(mode_done, mode_lock);
    bool ok = mode_request.ok;
    bool dropped = stopping;
    SDL_UnlockMutex(mode_lock);
    if (dropped)
        fprintf(stderr, "output: %s dropped, the emulator is closing\n",
                is_aspect ? "aspect change" : "mode switch");
    return ok;
}

bool output_set_mode(FbResolution resolution, bool double_buffer)
{
    return request(false, resolution, double_buffer, OUTPUT_ASPECT_4_3);
}

bool output_set_aspect(OutputAspect new_aspect)
{
    // Core 0 is the only one that switches modes, so `shown` holds still.
    if (!output_aspect_allowed(new_aspect, shown))
        return false;
    if (window == nullptr) {   // not started: the window opens at this aspect
        SDL_SetAtomicInt(&aspect, (int)new_aspect);
        return true;
    }
    return request(true, FB_RES_640X480, false, new_aspect);
}

// Main thread: the screen changes width; the window keeps its height.
static bool change_aspect(OutputAspect new_aspect)
{
    SDL_SetAtomicInt(&aspect, (int)new_aspect);
    int width, height;
    SDL_GetWindowSize(window, &width, &height);
    SDL_SetWindowSize(window, (int)SDL_roundf((float)height * (float)screen_width() / SCREEN_HEIGHT),
                      height);
    SDL_SetRenderLogicalPresentation(renderer, screen_width(), SCREEN_HEIGHT,
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
    return create_texture();
}

uint32_t output_vsync_count(void)
{
    return (uint32_t)SDL_GetAtomicInt(&vsyncs);
}

// The whole frame is read at once (output_frame): never in the middle of it.
int output_scan_row(void)
{
    return OUTPUT_NO_BEAM;
}

// Between two frames: nothing reads the framebuffer now.
static void switch_mode_if_asked(void)
{
    SDL_LockMutex(mode_lock);
    if (mode_request.pending && mode_request.is_aspect) {
        mode_request.ok = change_aspect(mode_request.aspect);
        mode_request.pending = false;
        SDL_SignalCondition(mode_done);
    } else if (mode_request.pending) {
        mode_request.ok = fb_set_mode(shown, mode_request.resolution, mode_request.double_buffer);
        // The framebuffer may have changed size even on failure (old mode back).
        if (!create_texture())
            mode_request.ok = false;
        mode_request.pending = false;
        SDL_SignalCondition(mode_done);
    }
    SDL_UnlockMutex(mode_lock);
}

static void stop_mode_switches(void)
{
    SDL_LockMutex(mode_lock);
    stopping = true;
    mode_request.pending = false;
    SDL_SignalCondition(mode_done);
    SDL_UnlockMutex(mode_lock);
}

// Stretches each row of src (width x height RGBA) to soft_width samples and
// blurs it with a [1 2 1] kernel; the row ends repeat their edge sample.
static void soften(const uint8_t *src, int width, int height, uint8_t *dst, int soft_width)
{
    for (int y = 0; y < height; y++) {
        const uint8_t *row = src + (size_t)y * width * 4;
        uint8_t *out = dst + (size_t)y * soft_width * 4;
        for (int x = 0; x < soft_width; x++) {
            const uint8_t *left = row + (x > 0 ? x - 1 : 0) * width / soft_width * 4;
            const uint8_t *mid = row + x * width / soft_width * 4;
            const uint8_t *right =
                row + (x < soft_width - 1 ? x + 1 : x) * width / soft_width * 4;
            for (int c = 0; c < 3; c++)
                out[x * 4 + c] = (uint8_t)((left[c] + 2 * mid[c] + right[c] + 2) / 4);
            out[x * 4 + 3] = 255;
        }
    }
}

static void upload_framebuffer(void)
{
    fb_screen_to_rgb(shown, fb_pointer_frame(shown), rgba, 4);
    bool ok;
    if (soft) {
        soften(rgba, shown->width, shown->height, soft_rgba, soft_width());
        ok = SDL_UpdateTexture(texture, nullptr, soft_rgba, soft_width() * 4);
    } else {
        ok = SDL_UpdateTexture(texture, nullptr, rgba, shown->width * 4);
    }
    if (!ok)
        fprintf(stderr, "output: cannot update texture: %s\n", SDL_GetError());
}

// With vsync on, a 60 Hz timer and a ~60 Hz monitor would beat against each
// other and drop to 30 frames/s, so the monitor alone paces then.
static void wait_next_frame(void)
{
    if (paced_by_display)
        return;
    next_frame_ns += FRAME_NS;
    Uint64 now = SDL_GetTicksNS();
    if (next_frame_ns > now)
        SDL_DelayNS(next_frame_ns - now);
    else
        next_frame_ns = now; // fell behind: don't try to catch up
}

// Path of a new screenshot: timestamped, with -2, -3... if a file of that
// name exists (two shots in one second). Returns false if none is free.
static bool screenshot_path(char *path, size_t size)
{
    SDL_Time now;
    SDL_DateTime t;
    if (!SDL_GetCurrentTime(&now) || !SDL_TimeToDateTime(now, &t, true)) {
        fprintf(stderr, "output: screenshot: no clock: %s\n", SDL_GetError());
        return false;
    }
    for (int n = 1; n < 100; n++) {
        char suffix[8] = "";
        if (n > 1)
            snprintf(suffix, sizeof suffix, "-%d", n);
        int len = snprintf(path, size, "%s/fortuna-%04d%02d%02d-%02d%02d%02d%s.png",
                           screenshot_dir, t.year, t.month, t.day, t.hour, t.minute, t.second,
                           suffix);
        if (len < 0 || (size_t)len >= size) {
            fprintf(stderr, "output: screenshot: directory name too long: %s\n",
                    screenshot_dir);
            return false;
        }
        if (!SDL_GetPathInfo(path, nullptr))
            return true;
    }
    fprintf(stderr, "output: screenshot: no free file name in %s\n", screenshot_dir);
    return false;
}

// Between two frames, on the output's thread: the mode can't change under
// it. In single buffer mode Core 0 may be drawing, like on the real screen.
static void save_screenshot(void)
{
    char path[4096];
    if (!screenshot_path(path, sizeof path))
        return;
    int w = shown->width;
    int h = shown->height;
    uint8_t *rgb = malloc((size_t)w * (size_t)h * 3);
    if (rgb == nullptr) {
        fprintf(stderr, "output: screenshot: out of memory\n");
        return;
    }
    fb_shown_to_rgb(shown, rgb, 3);
    if (stbi_write_png(path, w, h, 3, rgb, w * 3))
        printf("output: screenshot %dx%d saved to %s\n", w, h, path);
    else
        fprintf(stderr, "output: screenshot: cannot write %s\n", path);
    free(rgb);
}

static bool is_screenshot_key(const SDL_KeyboardEvent *key)
{
    return key->key == SDLK_F11 && !key->repeat && (key->mod & SDL_KMOD_CTRL) &&
           (key->mod & SDL_KMOD_SHIFT);
}

bool output_frame(void)
{
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            stop_mode_switches();
            return false;
        }
        if (event.type == SDL_EVENT_KEY_DOWN && is_screenshot_key(&event.key))
            save_screenshot();
    }

    switch_mode_if_asked();

    // Reading the framebuffer out is the VGA's active frame; the VSync
    // comes after it, at the start of blanking, as on the Pico: the VSync
    // count goes up, then a requested swap takes effect (shown from the next
    // frame on; "frame shown" reports the count). Core 0 draws as soon as it
    // sees either (the demo's next frame, a window dragged by the card), so
    // it draws while the present waits for the monitor, not while the
    // framebuffer is read.
    upload_framebuffer();
    SDL_AddAtomicInt(&vsyncs, 1);
    fb_vsync(shown);
    fb_fps_vsync(shown);
    SDL_RenderClear(renderer);
    SDL_FRect picture;
    output_sdl_picture(&picture);
    SDL_RenderTexture(renderer, texture, nullptr, &picture);
    SDL_RenderPresent(renderer);
    wait_next_frame();
    return true;
}

void output_stop(void)
{
    // The Core 0 thread has stopped by now, so nobody waits on these.
    SDL_DestroyCondition(mode_done);
    SDL_DestroyMutex(mode_lock);
    mode_done = nullptr;
    mode_lock = nullptr;
    free(rgba);
    rgba = nullptr;
    free(soft_rgba);
    soft_rgba = nullptr;
    SDL_DestroyAudioStream(bell_stream);
    bell_stream = nullptr;
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    texture = nullptr;
    renderer = nullptr;
    window = nullptr;
    shown = nullptr;
}
