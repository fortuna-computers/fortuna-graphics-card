// fvb-convert: PNG, JPG or BMP to FVB, the card's image format.
//
//   fvb-convert [OPTIONS] INPUT OUTPUT.fvb
//   fvb-convert --write-palette FILE.pal
//   fvb-convert --to-png INPUT.fvb OUTPUT.png
//
// By default every opaque pixel must already be a card color (draw with the
// palette from --write-palette); --dither maps other colors. The output is raw
// or RLE, whichever is smaller, unless --raw or --rle forces one.
#include "convert.h"
#include "palette_file.h"

#include "framebuffer/palette.h"
#include "images/fvb.h"
#include "stb_image.h"
#include "stb_image_write.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum { FORMAT_AUTO, FORMAT_RAW, FORMAT_RLE } format_choice;

static void usage(void)
{
    fprintf(stderr,
            "usage: fvb-convert [OPTIONS] INPUT OUTPUT.fvb   (INPUT: PNG, JPG or BMP)\n"
            "       fvb-convert --write-palette FILE.pal      (card palette, JASC-PAL for GrafX2)\n"
            "       fvb-convert --to-png INPUT.fvb OUTPUT.png (e.g. a card screenshot)\n"
            "options:\n"
            "  --dither=fs        Floyd-Steinberg dithering for colors outside the palette\n"
            "  --dither=ordered   4x4 Bayer dithering\n"
            "                     (default: no dithering, every pixel must be a card color)\n"
            "  --transparent N    color index 0-15 for pixels with alpha < 128\n"
            "                     (default: the color those pixels share, e.g. a PNG color key)\n"
            "  --raw, --rle       force the format (default: the smaller one)\n");
}

static int write_palette(const char *path)
{
    FILE *file = fopen(path, "w");
    if (file == nullptr) {
        perror(path);
        return EXIT_FAILURE;
    }
    bool ok = palette_write_jasc(file);
    if (fclose(file) != 0 || !ok) {
        fprintf(stderr, "fvb-convert: error writing %s\n", path);
        return EXIT_FAILURE;
    }
    printf("%s: card palette, 16 colors\n", path);
    return EXIT_SUCCESS;
}

// Reads a whole file; null (logged) on error. *size gets its length.
static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    if (file == nullptr) {
        perror(path);
        return nullptr;
    }
    uint8_t *bytes = nullptr;
    size_t len = 0, cap = 0;
    for (;;) {
        if (len == cap) {
            cap = cap ? cap * 2 : 65536;
            uint8_t *more = realloc(bytes, cap);
            if (more == nullptr) {
                fprintf(stderr, "fvb-convert: %s: out of memory\n", path);
                free(bytes);
                fclose(file);
                return nullptr;
            }
            bytes = more;
        }
        size_t n = fread(bytes + len, 1, cap - len, file);
        len += n;
        if (n == 0)
            break;
    }
    bool error = ferror(file);
    fclose(file);
    if (error) {
        fprintf(stderr, "fvb-convert: error reading %s\n", path);
        free(bytes);
        return nullptr;
    }
    *size = len;
    return bytes;
}

// FVB to PNG in the card's palette; the transparent color, if any, becomes
// alpha 0.
static int fvb_to_png(const char *input, const char *output)
{
    size_t size;
    uint8_t *file = read_file(input, &size);
    if (file == nullptr)
        return EXIT_FAILURE;
    fvb_header header;
    if (size < FVB_HEADER_SIZE || !fvb_parse_header(file, &header)) {
        fprintf(stderr, "fvb-convert: %s: not an FVB file (bad header)\n", input);
        free(file);
        return EXIT_FAILURE;
    }
    if (header.width == 0 || header.height == 0) {
        fprintf(stderr, "fvb-convert: %s: empty image (%ux%u), no PNG written\n", input,
                header.width, header.height);
        free(file);
        return EXIT_FAILURE;
    }
    size_t count = (size_t)header.width * header.height;
    uint8_t *indices = malloc(count);
    uint8_t *rgba = malloc(count * 4);
    int status = EXIT_FAILURE;
    if (indices == nullptr || rgba == nullptr) {
        fprintf(stderr, "fvb-convert: out of memory for a %ux%u image\n", header.width,
                header.height);
    } else if (!fvb_decode(&header, file + FVB_HEADER_SIZE, size - FVB_HEADER_SIZE, indices)) {
        fprintf(stderr, "fvb-convert: %s: %s data doesn't match its %ux%u header "
                        "(%zu bytes of data)\n",
                input, header.format == FVB_RLE ? "RLE" : "raw", header.width, header.height,
                size - FVB_HEADER_SIZE);
    } else {
        for (size_t i = 0; i < count; i++) {
            uint32_t rgb = fb_palette[indices[i] & 0x0F];
            rgba[i * 4 + 0] = (uint8_t)(rgb >> 16);
            rgba[i * 4 + 1] = (uint8_t)(rgb >> 8);
            rgba[i * 4 + 2] = (uint8_t)rgb;
            rgba[i * 4 + 3] = indices[i] == header.transparent ? 0 : 0xFF;
        }
        if (stbi_write_png(output, header.width, header.height, 4, rgba, header.width * 4)) {
            printf("%s: %ux%u %s -> %s\n", input, header.width, header.height,
                   header.format == FVB_RLE ? "RLE" : "raw", output);
            status = EXIT_SUCCESS;
        } else {
            fprintf(stderr, "fvb-convert: cannot write %s\n", output);
        }
    }
    free(rgba);
    free(indices);
    free(file);
    return status;
}

static bool write_fvb(const char *path, const fvb_header *header, const uint8_t *data, size_t size)
{
    uint8_t bytes[FVB_HEADER_SIZE];
    fvb_write_header(header, bytes);
    FILE *file = fopen(path, "wb");
    if (file == nullptr) {
        perror(path);
        return false;
    }
    bool ok = fwrite(bytes, 1, sizeof bytes, file) == sizeof bytes
           && fwrite(data, 1, size, file) == size;
    if (fclose(file) != 0 || !ok) {
        fprintf(stderr, "fvb-convert: error writing %s\n", path);
        return false;
    }
    return true;
}

static int convert_file(const char *input, const char *output,
                        const convert_options *options, format_choice format)
{
    int w, h, channels;
    uint8_t *rgba = stbi_load(input, &w, &h, &channels, 4);
    if (rgba == nullptr) {
        fprintf(stderr, "fvb-convert: %s: %s\n", input, stbi_failure_reason());
        return EXIT_FAILURE;
    }
    if (w > UINT16_MAX || h > UINT16_MAX) {
        fprintf(stderr, "fvb-convert: %s: %dx%d is larger than FVB's 65535x65535\n", input, w, h);
        stbi_image_free(rgba);
        return EXIT_FAILURE;
    }

    size_t count = (size_t)w * (size_t)h;
    uint8_t *indices = malloc(count);
    uint8_t *raw = malloc(fvb_raw_size((uint16_t)w, (uint16_t)h));
    uint8_t *rle = malloc(count);
    int status = EXIT_FAILURE;
    char error[256];
    convert_result result;
    if (indices == nullptr || raw == nullptr || rle == nullptr) {
        fprintf(stderr, "fvb-convert: out of memory for a %dx%d image\n", w, h);
    } else if (!convert_rgba(rgba, w, h, options, indices, &result, error, sizeof error)) {
        fprintf(stderr, "fvb-convert: %s: %s\n", input, error);
    } else {
        size_t raw_size = fvb_raw_size((uint16_t)w, (uint16_t)h);
        fvb_pack_raw(indices, (uint16_t)w, (uint16_t)h, raw);
        size_t rle_size = fvb_encode_rle(indices, (uint16_t)w, (uint16_t)h, rle);
        bool use_rle = format == FORMAT_RLE || (format == FORMAT_AUTO && rle_size < raw_size);
        fvb_header header = {
            .version = FVB_VERSION,
            .width = (uint16_t)w,
            .height = (uint16_t)h,
            .transparent = (uint8_t)result.transparent,
            .format = use_rle ? FVB_RLE : FVB_RAW,
        };
        if (write_fvb(output, &header, use_rle ? rle : raw, use_rle ? rle_size : raw_size)) {
            printf("%s: %dx%d -> %s: %s, %zu bytes of data (raw %zu, RLE %zu)",
                   input, w, h, output, use_rle ? "RLE" : "raw",
                   use_rle ? rle_size : raw_size, raw_size, rle_size);
            if (result.transparent == FVB_NO_TRANSPARENCY)
                printf(", no transparency\n");
            else
                printf(", transparent color %d (%zu pixels)\n",
                       result.transparent, result.transparent_pixels);
            if (result.transparent != FVB_NO_TRANSPARENCY) {
                size_t opaque = 0;
                for (size_t i = 0; i < count; i++)
                    opaque += indices[i] == result.transparent;
                opaque -= result.transparent_pixels;
                if (opaque > 0)
                    fprintf(stderr, "fvb-convert: warning: %zu opaque pixels have color %d, "
                                    "the transparent color; the card will not draw them\n",
                            opaque, result.transparent);
            }
            status = EXIT_SUCCESS;
        }
    }
    free(rle);
    free(raw);
    free(indices);
    stbi_image_free(rgba);
    return status;
}

int main(int argc, char **argv)
{
    convert_options options = { .dither = DITHER_NONE, .transparent = CONVERT_AUTO_TRANSPARENT };
    format_choice format = FORMAT_AUTO;
    const char *files[2];
    int file_count = 0;
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (strcmp(arg, "--write-palette") == 0 && i + 1 < argc && argc == 3) {
            return write_palette(argv[++i]);
        } else if (strcmp(arg, "--to-png") == 0 && i == 1 && argc == 4) {
            return fvb_to_png(argv[2], argv[3]);
        } else if (strcmp(arg, "--dither=fs") == 0) {
            options.dither = DITHER_FLOYD_STEINBERG;
        } else if (strcmp(arg, "--dither=ordered") == 0) {
            options.dither = DITHER_ORDERED;
        } else if (strcmp(arg, "--transparent") == 0 && i + 1 < argc) {
            char *end;
            long n = strtol(argv[++i], &end, 10);
            if (*end != '\0' || end == argv[i] || n < 0 || n > 15) {
                fprintf(stderr, "fvb-convert: --transparent takes a color index 0-15, not '%s'\n",
                        argv[i]);
                return EXIT_FAILURE;
            }
            options.transparent = (int)n;
        } else if (strcmp(arg, "--raw") == 0) {
            format = FORMAT_RAW;
        } else if (strcmp(arg, "--rle") == 0) {
            format = FORMAT_RLE;
        } else if (strncmp(arg, "-", 1) != 0 && file_count < 2) {
            files[file_count++] = arg;
        } else {
            usage();
            return EXIT_FAILURE;
        }
    }
    if (file_count != 2) {
        usage();
        return EXIT_FAILURE;
    }
    return convert_file(files[0], files[1], &options, format);
}
