// Input for the visual emulator: the PC keyboard and mouse while the window
// has focus. SDL scancodes are USB HID key codes, so keys go to the input
// core as they are; key repeats are dropped (the card repeats by itself, in
// terminal mode only), and Ctrl+Shift+F11 is the emulator's screenshot key,
// not the card's. The card keeps its own lock state (Num Lock on at start),
// which may differ from the PC's; there are no LEDs to set. The card's
// pointer follows the OS cursor (window position converted to framebuffer
// pixels); each motion's movement is the change from the previous position.
// While the card shows its pointer, the OS cursor is hidden over the window.
//
// The output pumps SDL's events (output_frame, main thread); an event watch
// picks the input events out as they arrive, on the same thread, so input and
// output stay independent. A PC always has a keyboard and a mouse: connected
// from the start.
#include "input/input.h"
#include "input/input_core.h"

#include "framebuffer/pointer.h"
#include "output/sdl/output_sdl.h"

#include <SDL3/SDL.h>

#include <stdio.h>

static Framebuffer *pointer_fb;
static uint8_t held;          // INPUT_BUTTON_* bits
static bool cursor_hidden;

static int button_bit(Uint8 sdl_button)
{
    switch (sdl_button) {
    case SDL_BUTTON_LEFT:   return 1 << INPUT_BUTTON_LEFT;
    case SDL_BUTTON_RIGHT:  return 1 << INPUT_BUTTON_RIGHT;
    case SDL_BUTTON_MIDDLE: return 1 << INPUT_BUTTON_MIDDLE;
    default:                return 0;
    }
}

// Window coordinates -> framebuffer pixels, through the output's letterboxed
// logical presentation and the picture inside it (output_sdl_picture). Outside the picture the pointer stops at the
// edge (input core).
static void move_to(SDL_WindowID window_id, float wx, float wy)
{
    SDL_Renderer *renderer = SDL_GetRenderer(SDL_GetWindowFromID(window_id));
    float lx, ly;
    if (renderer == nullptr || !SDL_RenderCoordinatesFromWindow(renderer, wx, wy, &lx, &ly))
        return;
    SDL_FRect picture;
    output_sdl_picture(&picture);
    int x = (int)SDL_floorf((lx - picture.x) * (float)pointer_fb->width / picture.w);
    int y = (int)SDL_floorf((ly - picture.y) * (float)pointer_fb->height / picture.h);
    int dx = SDL_clamp(x - pointer_fb->pointer.x, INT16_MIN, INT16_MAX);
    int dy = SDL_clamp(y - pointer_fb->pointer.y, INT16_MIN, INT16_MAX);
    if (dx != 0 || dy != 0)
        input_mouse_report((int16_t)dx, (int16_t)dy, 0, held);
}

static bool is_screenshot_key(const SDL_KeyboardEvent *key)
{
    return key->scancode == SDL_SCANCODE_F11 && (key->mod & SDL_KMOD_CTRL)
           && (key->mod & SDL_KMOD_SHIFT);
}

static bool SDLCALL watch(void *unused, SDL_Event *event)
{
    (void)unused;
    switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (!event->key.repeat && !is_screenshot_key(&event->key)
            && event->key.scancode < 256)
            input_key((uint8_t)event->key.scancode, event->key.down);
        break;
    case SDL_EVENT_MOUSE_MOTION:
        move_to(event->motion.windowID, event->motion.x, event->motion.y);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        move_to(event->button.windowID, event->button.x, event->button.y);
        int bit = button_bit(event->button.button);
        held = (uint8_t)(event->button.down ? held | bit : held & ~bit);
        input_mouse_report(0, 0, 0, held);
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
        // Whole notches from the fractional scroll (touchpads): SDL 3.4's
        // integer_y does the same, but 3.2 (Raspberry Pi OS) lacks it.
        static float wheel_y;
        float y = event->wheel.y;
        if (event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
            y = -y;
        wheel_y += y;
        int notches = (int)wheel_y;   // toward zero: the remainder waits for more
        wheel_y -= (float)notches;
        if (notches != 0)
            input_mouse_report(0, 0, (int8_t)SDL_clamp(notches, INT8_MIN, INT8_MAX), held);
        break;
    }
    default:
        break;
    }
    return true;
}

bool input_start(Framebuffer *fb)
{
    input_core_init(fb);
    pointer_fb = fb;
    held = 0;
    cursor_hidden = false;
    if (!SDL_AddEventWatch(watch, nullptr)) {
        fprintf(stderr, "input: cannot watch SDL events: %s\n", SDL_GetError());
        return false;
    }
    input_keyboard_connected(true);
    input_mouse_connected(true);
    return true;
}

void input_poll(void)
{
    if (pointer_fb == nullptr)
        return;
    FbPointerFrame p = fb_pointer_frame(pointer_fb);
    if (p.visible == cursor_hidden)
        return;
    cursor_hidden = p.visible;
    if (cursor_hidden)
        SDL_HideCursor();
    else
        SDL_ShowCursor();
}
