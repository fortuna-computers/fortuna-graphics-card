// Visual emulator (SDL3), walking skeleton: draws the test picture and shows
// it until the window is closed.
#include "framebuffer/framebuffer.h"
#include "output/output.h"
#include "skeleton/skeleton.h"

#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    Framebuffer fb;
    if (!fb_init(&fb, 640, 480)) {
        fprintf(stderr, "fortuna: cannot allocate 640x480 framebuffer\n");
        return EXIT_FAILURE;
    }
    skeleton_draw(&fb);
    if (!output_start(&fb)) {
        fb_free(&fb);
        return EXIT_FAILURE;
    }
    while (output_frame())
        ;
    output_stop();
    fb_free(&fb);
    return EXIT_SUCCESS;
}
