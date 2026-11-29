// fortuna-term's size-report filter (task 12.4): reports out, everything
// else through unchanged, however the bytes are split.
#include "check.h"

#include "size_filter.h"

#include <string.h>

// Feeds text in pieces of `step` bytes, flushes at the end; returns what
// came out as a C string.
static const char *filter(SizeFilter *f, const char *text, size_t step)
{
    static char result[512];
    uint8_t out[64 + SIZE_FILTER_HELD_MAX];
    size_t len = 0;
    size_t n = strlen(text);
    for (size_t i = 0; i < n; i += step) {
        size_t chunk = n - i < step ? n - i : step;
        size_t got = size_filter_feed(f, (const uint8_t *)text + i, chunk, out);
        memcpy(&result[len], out, got);
        len += got;
    }
    len += size_filter_flush(f, (uint8_t *)&result[len]);
    result[len] = '\0';
    return result;
}

static void test_report_removed(void)
{
    for (size_t step = 1; step <= 8; step++) {
        SizeFilter f = {};
        CHECK(strcmp(filter(&f, "ab\033[8;34;91tcd", step), "abcd") == 0);
        CHECK(f.changed && f.rows == 34 && f.cols == 91);
    }
    SizeFilter f = {};
    CHECK(strcmp(filter(&f, "\033[8;24;80t\033[8;34;91t", 3), "") == 0);
    CHECK(f.rows == 34 && f.cols == 91);
}

// Other sequences, near misses and lone escapes pass through untouched.
static void test_others_pass(void)
{
    const char *texts[] = {
        "\033[31mred\033[m", "\033[8;34t", "\033[8;;91t", "\033[8;34;91x", "\033[8;34;91;1t",
        "\033[18t", "\033\033[8;", "\033", "\033[8;123456;1t", "\033[?1;2c", "plain text",
    };
    for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
        for (size_t step = 1; step <= 4; step++) {
            SizeFilter f = {};
            CHECK(strcmp(filter(&f, texts[i], step), texts[i]) == 0);
            CHECK(!f.changed);
        }
    }
    // A failed start followed by a real report.
    SizeFilter f = {};
    CHECK(strcmp(filter(&f, "\033[8\033[8;2;3t!", 1), "\033[8!") == 0);
    CHECK(f.rows == 2 && f.cols == 3);
}

int main(void)
{
    test_report_removed();
    test_others_pass();
    return check_exit_code();
}
