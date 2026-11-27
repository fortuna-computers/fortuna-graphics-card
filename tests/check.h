// In-house test check macro: no framework. CHECK logs each failure with its
// location and keeps going; check_exit_code() ends the test.
#pragma once

#include <stdio.h>
#include <stdlib.h>

static int check_failures;
static int check_count;

#define CHECK(condition) check_record((condition), #condition, __FILE__, __LINE__)

static inline void check_record(bool ok, const char *text, const char *file, int line)
{
    check_count++;
    if (!ok) {
        check_failures++;
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", file, line, text);
    }
}

static inline int check_exit_code(void)
{
    printf("%d checks, %d failed\n", check_count, check_failures);
    return check_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
