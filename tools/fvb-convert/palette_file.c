#include "palette_file.h"

#include "framebuffer/palette.h"

bool palette_write_jasc(FILE *file)
{
    fprintf(file, "JASC-PAL\n0100\n16\n");
    for (int i = 0; i < 16; i++) {
        uint32_t c = fb_palette[i];
        fprintf(file, "%u %u %u\n",
                (unsigned)(c >> 16 & 0xFF), (unsigned)(c >> 8 & 0xFF), (unsigned)(c & 0xFF));
    }
    return !ferror(file);
}
