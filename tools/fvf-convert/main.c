// fvf-convert: a character sheet (PNG) plus a font description (text) to
// FVF, the card's font format.
//
//   fvf-convert SHEET.png FONT.txt OUTPUT.fvf
//   fvf-convert --c NAME SHEET.png FONT.txt OUTPUT.c   (built-in font source)
//
// The description format is in description.h; how the sheet is read, in
// sheet.h.
#include "c_source.h"
#include "description.h"
#include "sheet.h"

#include "fonts/fvf.h"
#include "stb_image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_DESCRIPTION = 64 * 1024 };

static void usage(void)
{
    fprintf(stderr,
            "usage: fvf-convert [--c NAME] SHEET.png FONT.txt OUTPUT\n"
            "  --c NAME   write C source for the built-in font font_NAME\n"
            "             (src/fonts/builtin/) instead of an FVF file\n"
            "  SHEET.png  characters side by side, opaque pixels are ink,\n"
            "             transparent pixels are background; a sheet with no\n"
            "             transparent pixels: light pixels are ink\n"
            "  FONT.txt   font description, e.g.\n"
            "               size 7x14\n"
            "               replacement ?\n"
            "               range U+0020 U+007E\n");
}

// The whole file, NUL-terminated, or nullptr after printing the reason.
static char *read_text(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == nullptr) {
        perror(path);
        return nullptr;
    }
    char *text = malloc(MAX_DESCRIPTION + 1);
    size_t length = text == nullptr ? 0 : fread(text, 1, MAX_DESCRIPTION + 1, file);
    bool ok = text != nullptr && !ferror(file) && length <= MAX_DESCRIPTION;
    fclose(file);
    if (!ok) {
        fprintf(stderr, "fvf-convert: %s: unreadable or larger than %d bytes\n",
                path, MAX_DESCRIPTION);
        free(text);
        return nullptr;
    }
    text[length] = '\0';
    if (strlen(text) != length) {
        fprintf(stderr, "fvf-convert: %s: contains a NUL byte, not a text file\n", path);
        free(text);
        return nullptr;
    }
    return text;
}

static bool write_fvf(const char *path, const font_description *d, uint16_t columns,
                      const uint8_t *bits, size_t size)
{
    fvf_header header = {
        .version = FVF_VERSION, .format = FVF_UNCOMPRESSED,
        .char_width = d->char_width, .char_height = d->char_height,
        .columns = columns, .range_count = (uint8_t)d->range_count,
        .replacement = d->replacement,
    };
    FILE *file = fopen(path, "wb");
    if (file == nullptr) {
        perror(path);
        return false;
    }
    uint8_t bytes[FVF_HEADER_SIZE];
    fvf_write_header(&header, bytes);
    bool ok = fwrite(bytes, 1, FVF_HEADER_SIZE, file) == FVF_HEADER_SIZE;
    for (int i = 0; ok && i < d->range_count; i++) {
        uint8_t range[FVF_RANGE_SIZE];
        fvf_write_range(&d->ranges[i], range);
        ok = fwrite(range, 1, FVF_RANGE_SIZE, file) == FVF_RANGE_SIZE;
    }
    ok = ok && fwrite(bits, 1, size, file) == size;
    if (fclose(file) != 0 || !ok) {
        fprintf(stderr, "fvf-convert: error writing %s\n", path);
        return false;
    }
    return true;
}

static bool write_c(const char *path, const char *name, const char *sheet_path,
                    const char *description_path, const font_description *d, uint16_t columns,
                    const uint8_t *bits)
{
    if (d->char_count > UINT16_MAX) {
        fprintf(stderr, "fvf-convert: %u characters, a built-in font holds at most %d\n",
                (unsigned)d->char_count, UINT16_MAX);
        return false;
    }
    FILE *file = fopen(path, "w");
    if (file == nullptr) {
        perror(path);
        return false;
    }
    char source[512];
    snprintf(source, sizeof source, "%s and %s", sheet_path, description_path);
    bool ok = c_source_write(file, name, source, d, columns, bits);
    if (fclose(file) != 0 || !ok) {
        fprintf(stderr, "fvf-convert: error writing %s\n", path);
        return false;
    }
    printf("%s: font_%s, %dx%d, %u characters in %d ranges\n", path, name, d->char_width,
           d->char_height, (unsigned)d->char_count, d->range_count);
    return true;
}

static int convert(const char *c_name, const char *sheet_path, const char *description_path,
                   const char *output)
{
    char *text = read_text(description_path);
    if (text == nullptr)
        return EXIT_FAILURE;
    font_description d;
    char error[200];
    bool parsed = description_parse(text, &d, error, sizeof error);
    free(text);
    if (!parsed) {
        fprintf(stderr, "fvf-convert: %s: %s\n", description_path, error);
        return EXIT_FAILURE;
    }

    int w, h, channels;
    uint8_t *rgba = stbi_load(sheet_path, &w, &h, &channels, 4);
    if (rgba == nullptr) {
        fprintf(stderr, "fvf-convert: %s: %s\n", sheet_path, stbi_failure_reason());
        return EXIT_FAILURE;
    }
    uint8_t *bits = nullptr;
    size_t size;
    sheet_result result;
    bool packed = sheet_pack(rgba, w, h, &d, &bits, &size, &result, error, sizeof error);
    stbi_image_free(rgba);
    if (!packed) {
        fprintf(stderr, "fvf-convert: %s: %s\n", sheet_path, error);
        return EXIT_FAILURE;
    }

    if (result.ink_from_brightness)
        printf("%s: no transparent pixels, light pixels are ink\n", sheet_path);
    int status = EXIT_FAILURE;
    if (c_name != nullptr) {
        if (write_c(output, c_name, sheet_path, description_path, &d, result.columns, bits))
            status = EXIT_SUCCESS;
    } else if (write_fvf(output, &d, result.columns, bits, size)) {
        size_t total = FVF_HEADER_SIZE + (size_t)d.range_count * FVF_RANGE_SIZE + size;
        printf("%s: %dx%d font, %u characters in %d ranges, %u per row, "
               "replacement U+%04X, %zu bytes\n",
               output, d.char_width, d.char_height, (unsigned)d.char_count, d.range_count,
               (unsigned)result.columns, (unsigned)d.replacement, total);
        if (result.dropped_ink > 0)
            fprintf(stderr, "fvf-convert: warning: %zu ink pixels after the last character "
                            "were dropped (is a range missing?)\n", result.dropped_ink);
        status = EXIT_SUCCESS;
    }
    if (status == EXIT_SUCCESS && result.dropped_ink > 0 && c_name != nullptr)
        fprintf(stderr, "fvf-convert: warning: %zu ink pixels after the last character "
                        "were dropped (is a range missing?)\n", result.dropped_ink);
    free(bits);
    return status;
}

int main(int argc, char **argv)
{
    const char *c_name = nullptr;
    if (argc == 6 && strcmp(argv[1], "--c") == 0) {
        c_name = argv[2];
        for (const char *c = c_name; *c != '\0'; c++) {
            if (!(*c == '_' || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9'))) {
                fprintf(stderr, "fvf-convert: --c %s: use lowercase letters, digits and _\n",
                        c_name);
                return EXIT_FAILURE;
            }
        }
        argv += 2;
        argc -= 2;
    }
    if (argc != 4 || argv[1][0] == '-') {
        usage();
        return EXIT_FAILURE;
    }
    return convert(c_name, argv[1], argv[2], argv[3]);
}
