// Output for the visual emulator: an SDL3 window at scale 2, resizable with
// the aspect ratio kept, refreshed by its own ~60 Hz timer.
#include "output/output.h"

#include "framebuffer/palette.h"

#include <SDL3/SDL.h>

enum { WINDOW_SCALE = 2 };
static const Uint64 FRAME_NS = SDL_NS_PER_SECOND / 60;

static const Framebuffer *shown;
static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static Uint64 next_frame_ns;

bool output_start(const Framebuffer *fb)
{
    shown = fb;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("output: SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    if (!SDL_CreateWindowAndRenderer("Fortuna", fb->width * WINDOW_SCALE, fb->height * WINDOW_SCALE,
                                     SDL_WINDOW_RESIZABLE, &window, &renderer)) {
        SDL_Log("output: cannot create %dx%d window: %s", fb->width * WINDOW_SCALE,
                fb->height * WINDOW_SCALE, SDL_GetError());
        return false;
    }
    SDL_SetRenderLogicalPresentation(renderer, fb->width, fb->height, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING,
                                fb->width, fb->height);
    if (texture == nullptr) {
        SDL_Log("output: cannot create texture: %s", SDL_GetError());
        return false;
    }
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    next_frame_ns = SDL_GetTicksNS();
    return true;
}

static void upload_framebuffer(void)
{
    void *pixels;
    int pitch;
    if (!SDL_LockTexture(texture, nullptr, &pixels, &pitch)) {
        SDL_Log("output: cannot lock texture: %s", SDL_GetError());
        return;
    }
    for (int y = 0; y < shown->height; y++) {
        Uint32 *row = (Uint32 *)((Uint8 *)pixels + y * pitch);
        for (int x = 0; x < shown->width; x++)
            row[x] = fb_palette[fb_get_pixel(shown, x, y)];
    }
    SDL_UnlockTexture(texture);
}

static void wait_next_frame(void)
{
    next_frame_ns += FRAME_NS;
    Uint64 now = SDL_GetTicksNS();
    if (next_frame_ns > now)
        SDL_DelayNS(next_frame_ns - now);
    else
        next_frame_ns = now; // fell behind: don't try to catch up
}

bool output_frame(void)
{
    SDL_Event event;
    while (SDL_PollEvent(&event))
        if (event.type == SDL_EVENT_QUIT)
            return false;

    upload_framebuffer();
    SDL_RenderClear(renderer);
    SDL_RenderTexture(renderer, texture, nullptr, nullptr);
    SDL_RenderPresent(renderer);
    wait_next_frame();
    return true;
}

void output_stop(void)
{
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    texture = nullptr;
    renderer = nullptr;
    window = nullptr;
    shown = nullptr;
}
