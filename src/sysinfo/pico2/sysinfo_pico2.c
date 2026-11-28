// System information on the Pico 2.
//
// Total memory is the whole SRAM; available memory and the largest free
// block describe the slot memory arena, since that is what uploads come from.
#include "sysinfo/sysinfo.h"

#include "framebuffer/slot_memory.h"
#include "input/input_core.h"
#include "output/output.h"

#include <hardware/regs/addressmap.h>

void sysinfo_get(SysInfo *info)
{
    *info = (SysInfo){
        .total_memory = SRAM_END - SRAM_BASE,   // 520 KB
        .available_memory = (uint32_t)slot_available(),
        .largest_free_block = (uint32_t)slot_largest_free(),
        // 640x480 double buffer (300 KB) always fits: a mode switch empties the slots and
        // gives their arena back before the framebuffer is reallocated.
        .resolutions_single = output_resolutions(),
        .resolutions_double = output_resolutions(),
        .keyboard_connected = input_keyboard_is_connected(),
        .mouse_connected = input_mouse_is_connected(),
        .output_type = SYSINFO_OUTPUT_VGA,
        .max_spi_clock_khz = 1200,   // drawing keeps up with the link below ~1.7 MHz (no busy pin yet)
    };
}
