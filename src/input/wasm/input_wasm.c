// Input for the WebAssembly build: the page's mouse events on the canvas
// (shell.html) call the exported functions below with framebuffer pixels.
// The card's pointer follows the browser cursor, which is hidden over the
// canvas while the card shows its pointer. Single-threaded; a browser always
// has a mouse: connected from the start.
#include "input/input.h"
#include "input/input_core.h"

#include "framebuffer/pointer.h"

#include <emscripten.h>

EM_JS(void, js_show_cursor, (bool show), {
    document.getElementById("screen").style.cursor = show ? "" : "none";
})

static Framebuffer *pointer_fb;
static uint8_t held;
static bool cursor_hidden;

bool input_start(Framebuffer *fb)
{
    input_core_init(fb);
    pointer_fb = fb;
    held = 0;
    cursor_hidden = false;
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
    js_show_cursor(!cursor_hidden);
}

// The cursor is at framebuffer pixel (x, y) with `buttons` held (the DOM's
// MouseEvent.buttons: bit 0 left, 1 right, 2 middle, the same as ours).
EMSCRIPTEN_KEEPALIVE void input_wasm_mouse(int x, int y, int buttons)
{
    if (pointer_fb == nullptr)
        return;
    int dx = x - pointer_fb->pointer.x;
    int dy = y - pointer_fb->pointer.y;
    held = (uint8_t)buttons;
    input_mouse_report((int16_t)dx, (int16_t)dy, 0, held);
}

// Wheel notches, positive = up.
EMSCRIPTEN_KEEPALIVE void input_wasm_wheel(int notches)
{
    if (pointer_fb == nullptr || notches == 0)
        return;
    input_mouse_report(0, 0, (int8_t)(notches > 127 ? 127 : notches < -127 ? -127 : notches), held);
}
