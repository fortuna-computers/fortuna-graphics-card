// fprintf(stderr/stdout, ...) through the Pico SDK's printf, like printf.
// The SDK wraps printf and vprintf only; fprintf would reach newlib's own
// formatter, which doesn't know %zu: the size was skipped, the next %s got it
// as a pointer, and core 0 hard-faulted (seen with stale bytes in the config
// sector of a new Pico). Linked with -Wl,--wrap=fprintf (CMakeLists.txt).
#include <stdarg.h>
#include <stdio.h>

int __wrap_fprintf(FILE *stream, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    // stdout and stderr both go to RTT; no other stream is open on the Pico.
    int n = stream == stdout || stream == stderr ? vprintf(format, args) : vfprintf(stream, format, args);
    va_end(args);
    return n;
}
