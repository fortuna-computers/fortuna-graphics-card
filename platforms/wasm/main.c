// WebAssembly build: starts in terminal mode (the page's UART field); the browser calls frame()
// on every animation frame. Each frame also forwards the keyboard and mouse
// events the page fed in (input_wasm.c) to the event stream. The page plays the host through
// Module.fortunaTransfer (shell.html).
#include "comm/comm.h"
#include "framebuffer/framebuffer.h"
#include "input/input.h"
#include "output/output.h"

#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>

static Framebuffer fb;

static void frame(void)
{
    comm_poll();
    input_poll();
    output_frame();
}

int main(void)
{
    if (!fb_set_mode(&fb, FB_RES_640X480, false)) {
        fprintf(stderr, "fortuna: cannot allocate 640x480 framebuffer\n");
        return EXIT_FAILURE;
    }
    if (!output_start(&fb) || !input_start(&fb) || !comm_init(&fb))
        return EXIT_FAILURE;
    comm_start_terminal();   // as the card at power-up
    emscripten_set_main_loop(frame, 0, true);
}
