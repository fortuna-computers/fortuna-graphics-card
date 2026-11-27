// WebAssembly build, walking skeleton: draws the test picture; the browser
// calls frame() on every animation frame.
#include "framebuffer/framebuffer.h"
#include "output/output.h"
#include "skeleton/skeleton.h"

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
    if (!fb_init(&fb, 640, 480)) {
        fprintf(stderr, "fortuna: cannot allocate 640x480 framebuffer\n");
        return EXIT_FAILURE;
    }
    skeleton_draw(&fb);
    if (!output_start(&fb))
        return EXIT_FAILURE;
    emscripten_set_main_loop(frame, 0, true);
}
