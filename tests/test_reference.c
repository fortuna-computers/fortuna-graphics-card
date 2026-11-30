// Task 10.2: the reference-image helper itself.
#include "check.h"
#include "reference.h"

#include <stdio.h>

#include "stb_image.h"
#include "stb_image_write.h"

static bool file_exists(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file != nullptr)
        fclose(file);
    return file != nullptr;
}

static void test_match_and_mismatch(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 8, 4));
    fb_hline(&fb, 1, 1, 5, 9);
    CHECK(reference_save(&fb, "ref_expected.png"));

    remove("ref_same.fail.png");
    CHECK(reference_compare(&fb, "ref_expected.png", "ref_same.fail.png"));
    CHECK(!file_exists("ref_same.fail.png"));

    fb_set_pixel(&fb, 7, 3, 2);
    remove("ref_diff.fail.png");
    CHECK(!reference_compare(&fb, "ref_expected.png", "ref_diff.fail.png"));
    CHECK(file_exists("ref_diff.fail.png"));

    // Report: three panels scaled up (8 px wide -> 32x), 4 px gaps.
    int w, h, channels;
    uint8_t *report = stbi_load("ref_diff.fail.png", &w, &h, &channels, 3);
    CHECK(report != nullptr);
    CHECK(w == 3 * 256 + 2 * 4 && h == 4 * 32);
    if (report != nullptr) {
        const uint8_t *diff_pixel = &report[((3 * 32) * w + 256 + 4 + 7 * 32) * 3];
        CHECK(diff_pixel[0] == 0xFF && diff_pixel[1] == 0 && diff_pixel[2] == 0);
        stbi_image_free(report);
    }
    fb_free(&fb);
}

static void test_size_mismatch(void)
{
    Framebuffer small = {}, big = {};
    CHECK(fb_init(&small, 4, 4));
    CHECK(fb_init(&big, 5, 4));
    CHECK(reference_save(&small, "ref_small.png"));
    CHECK(!reference_compare(&big, "ref_small.png", "ref_size.fail.png"));
    fb_free(&small);
    fb_free(&big);
}

static void test_missing_reference(void)
{
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 4, 4));
    CHECK(!reference_compare(&fb, "ref_does_not_exist.png", "ref_missing.fail.png"));
    fb_free(&fb);
}

static void test_color_not_in_palette(void)
{
    uint8_t rgb[2 * 2 * 3] = { [0] = 1, [1] = 2, [2] = 3 };   // #010203 at (0, 0)
    CHECK(stbi_write_png("ref_bad_color.png", 2, 2, 3, rgb, 2 * 3) != 0);
    Framebuffer fb = {};
    CHECK(fb_init(&fb, 2, 2));
    CHECK(!reference_compare(&fb, "ref_bad_color.png", "ref_bad_color.fail.png"));
    fb_free(&fb);
}

int main(void)
{
    test_match_and_mismatch();
    test_size_mismatch();
    test_missing_reference();
    test_color_not_in_palette();
    return check_exit_code();
}
