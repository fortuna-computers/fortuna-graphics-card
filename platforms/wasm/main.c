// WebAssembly build: starts with a black screen; the browser calls frame()
// on every animation frame. The page plays the host through
// Module.fortunaTransfer (shell.html).
#include "comm/comm.h"
#include "framebuffer/framebuffer.h"
#include "output/output.h"

#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>

static Framebuffer fb;

static void frame(void)
{
    output_frame();
}

int main(void)
{
    if (!fb_set_mode(&fb, FB_RES_640X480, false)) {
        fprintf(stderr, "fortuna: cannot allocate 640x480 framebuffer\n");
        return EXIT_FAILURE;
    }
    if (!output_start(&fb) || !comm_init(&fb))
        return EXIT_FAILURE;
    emscripten_set_main_loop(frame, 0, true);
}
