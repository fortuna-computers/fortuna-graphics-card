// Output for the visual emulator: an SDL3 window at scale 2, resizable with
// the aspect ratio kept, refreshed by its own ~60 Hz timer.
#include "output/output.h"

#include "framebuffer/palette.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>

enum { WINDOW_SCALE = 2 };
static const Uint64 FRAME_NS = SDL_NS_PER_SECOND / 60;

static const Framebuffer *shown;
static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static uint8_t *rgba;   // framebuffer converted for the texture
static Uint64 next_frame_ns;

bool output_start(const Framebuffer *fb)
{
    shown = fb;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "output: SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    if (!SDL_CreateWindowAndRenderer("Fortuna", fb->width * WINDOW_SCALE, fb->height * WINDOW_SCALE,
                                     SDL_WINDOW_RESIZABLE, &window, &renderer)) {
        fprintf(stderr, "output: cannot create %dx%d window: %s\n", fb->width * WINDOW_SCALE,
                fb->height * WINDOW_SCALE, SDL_GetError());
        output_stop();
        return false;
    }
    SDL_SetRenderLogicalPresentation(renderer, fb->width, fb->height, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                fb->width, fb->height);
    if (texture == nullptr) {
        fprintf(stderr, "output: cannot create texture: %s\n", SDL_GetError());
        output_stop();
        return false;
    }
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    rgba = malloc((size_t)fb->width * (size_t)fb->height * 4);
    if (rgba == nullptr) {
        fprintf(stderr, "output: out of memory for %dx%d RGBA buffer\n", fb->width, fb->height);
        output_stop();
        return false;
    }
    next_frame_ns = SDL_GetTicksNS();
    return true;
}

static void upload_framebuffer(void)
{
    fb_to_rgb(shown, rgba, 4);
    if (!SDL_UpdateTexture(texture, nullptr, rgba, shown->width * 4))
        fprintf(stderr, "output: cannot update texture: %s\n", SDL_GetError());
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
    free(rgba);
    rgba = nullptr;
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    texture = nullptr;
    renderer = nullptr;
    window = nullptr;
    shown = nullptr;
}
