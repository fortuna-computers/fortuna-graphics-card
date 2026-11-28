// System information on the Pico 2.
//
// Memory figures describe the heap (the RAM left for allocation after the
// firmware's static data), since that is what uploads and buffers come from.
#include "sysinfo/sysinfo.h"

#include <malloc.h>
#include <stdlib.h>
#include <unistd.h>

// Heap bounds from the Pico SDK linker script.
extern char __end__;
extern char __HeapLimit;

// Largest block malloc can hand out right now, found by bisection: newlib
// has no direct query, and this costs about 20 malloc/free pairs.
static uint32_t largest_free_block(uint32_t upper_bound)
{
    uint32_t low = 0;
    uint32_t high = upper_bound;
    while (low < high) {
        uint32_t mid = low + (high - low + 1) / 2;
        void *block = malloc(mid);
        if (block != nullptr) {
            free(block);
            low = mid;
        } else {
            high = mid - 1;
        }
    }
    return low;
}

void sysinfo_get(SysInfo *info)
{
    uint32_t total = (uint32_t)(&__HeapLimit - &__end__);
    struct mallinfo m = mallinfo();
    uint32_t never_used = (uint32_t)(&__HeapLimit - (char *)sbrk(0));
    uint32_t available = (uint32_t)m.fordblks + never_used;

    *info = (SysInfo){
        .total_memory = total,
        .available_memory = available,
        .largest_free_block = largest_free_block(available),
        .resolutions_single = SYSINFO_RES_640X480,   // others: task 6.4
        .resolutions_double = 0,
        .keyboard_connected = false,                 // until task 2
        .mouse_connected = false,
        .output_type = SYSINFO_OUTPUT_VGA,
        .max_spi_clock_mhz = 10,
    };
}
