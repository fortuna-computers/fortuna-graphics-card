// System information shared by the three emulators (SDL, test, WebAssembly).
//
// The emulators report fixed numbers shaped like a Pico 2, so tests stay
// deterministic and hosts see what a card would send: memory as in the
// starting mode (640x480, single buffer), whatever mode runs now.
#include "sysinfo/sysinfo.h"

#include "input/input_core.h"
#include "output/output.h"

enum {
    PICO2_RAM = 520 * 1024,
    EMULATED_FIRMWARE = 32 * 1024,   // rough static data + stacks of the Pico build
    FRAMEBUFFER_640X480 = 640 * 480 / 2,
    EMULATED_FREE = PICO2_RAM - EMULATED_FIRMWARE - FRAMEBUFFER_640X480,
};

void sysinfo_get(SysInfo *info)
{
    *info = (SysInfo){
        .total_memory = PICO2_RAM,
        .available_memory = EMULATED_FREE,
        .largest_free_block = EMULATED_FREE,
        .resolutions_single = output_resolutions(),
        .resolutions_double = output_resolutions(),   // like the Pico 2
        .keyboard_connected = false,   // until the keyboard (tasks 2.4-2.7)
        .mouse_connected = input_mouse_is_connected(),
        .output_type = SYSINFO_OUTPUT_EMULATOR,
        .max_spi_clock_khz = 1200,     // same as the Pico 2
    };
}
