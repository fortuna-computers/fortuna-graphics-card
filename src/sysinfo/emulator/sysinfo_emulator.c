// System information shared by the three emulators (SDL, test, WebAssembly).
//
// The emulators report fixed numbers shaped like a Pico 2, so tests stay
// deterministic and hosts see what a card would send: memory as in the
// starting mode (640x480, single buffer), whatever mode runs now, minus the
// uploaded images and fonts (the slot memory arena's free bytes). Slot memory has the same budget, so an upload that would
// not fit on a Pico 2 fails here too.
#include "sysinfo/sysinfo.h"

#include "framebuffer/slot_memory.h"
#include "input/input_core.h"
#include "output/output.h"

enum {
    PICO2_RAM = 520 * 1024,
    EMULATED_FIRMWARE = 32 * 1024,   // rough static data + stacks of the Pico build
    EMULATED_STACKS = 8 * 1024,      // the Pico 2's two scratch banks
    FRAMEBUFFER_640X480 = 640 * 480 / 2,
    EMULATED_FREE = PICO2_RAM - EMULATED_FIRMWARE - FRAMEBUFFER_640X480,
};
static_assert(EMULATED_FREE == FORTUNA_SLOT_BUDGET, "FORTUNA_SLOT_BUDGET in CMakeLists.txt");

void sysinfo_get(SysInfo *info)
{
    *info = (SysInfo){
        .total_memory = PICO2_RAM,
        .available_memory = (uint32_t)slot_available(),
        .largest_free_block = (uint32_t)slot_largest_free(),
        .resolutions_single = output_resolutions(),
        .resolutions_double = output_resolutions(),   // like the Pico 2
        .keyboard_connected = input_keyboard_is_connected(),
        .mouse_connected = input_mouse_is_connected(),
        .output_type = SYSINFO_OUTPUT_EMULATOR,
        .max_spi_clock_khz = 1200,     // same as the Pico 2
    };
}

// The Pico 2's layout with the rough firmware size above. The PC's heap
// isn't the card's, so heap_used stays 0: the RAM map then counts only the
// framebuffer and the slot memory arena.
void sysinfo_memory(SysMemory *memory)
{
    *memory = (SysMemory){
        .total = PICO2_RAM,
        .program = EMULATED_FIRMWARE - EMULATED_STACKS,
        .stacks = EMULATED_STACKS,
        .heap = PICO2_RAM - EMULATED_FIRMWARE,
        .heap_used = 0,
    };
}
