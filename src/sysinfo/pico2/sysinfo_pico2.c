// System information on the Pico 2.
//
// Total memory is the whole SRAM; available memory and the largest free
// block describe the heap, since that is what uploads and buffers come from.
#include "sysinfo/sysinfo.h"

#include "input/input_core.h"
#include "output/output.h"

#include <hardware/regs/addressmap.h>

#include <malloc.h>
#include <stdlib.h>
#include <unistd.h>

// End of the heap, from the Pico SDK linker script.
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
    struct mallinfo m = mallinfo();
    uint32_t never_used = (uint32_t)(&__HeapLimit - (char *)sbrk(0));
    uint32_t available = (uint32_t)m.fordblks + never_used;

    *info = (SysInfo){
        .total_memory = SRAM_END - SRAM_BASE,   // 520 KB
        .available_memory = available,
        .largest_free_block = largest_free_block(available),
        // 640x480 double buffer (300 KB) fits in the 520 KB with nothing uploaded; a mode
        // switch that no longer fits is rejected.
        .resolutions_single = output_resolutions(),
        .resolutions_double = output_resolutions(),
        .keyboard_connected = false,   // until the keyboard (tasks 2.4-2.7)
        .mouse_connected = input_mouse_is_connected(),
        .output_type = SYSINFO_OUTPUT_VGA,
        .max_spi_clock_khz = 1200,   // drawing keeps up with the link below ~1.7 MHz (no busy pin yet)
    };
}
