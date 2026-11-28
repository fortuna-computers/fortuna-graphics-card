// System information shared by the three emulators (SDL, test, WebAssembly).
//
// PROVISIONAL (doc/OPEN_QUESTIONS.md): the emulators report fixed numbers
// shaped like a Pico 2, so tests stay deterministic and hosts see what a card
// would send. Only 640x480 single buffer exists until task 6.4.
#include "sysinfo/sysinfo.h"

enum {
    EMULATED_HEAP = 512 * 1024,
    FRAMEBUFFER_640X480 = 640 * 480 / 2,
};

void sysinfo_get(SysInfo *info)
{
    *info = (SysInfo){
        .total_memory = EMULATED_HEAP,
        .available_memory = EMULATED_HEAP - FRAMEBUFFER_640X480,
        .largest_free_block = EMULATED_HEAP - FRAMEBUFFER_640X480,
        .resolutions_single = SYSINFO_RES_640X480,
        .resolutions_double = 0,
        .keyboard_connected = false,   // until the input module (task 2)
        .mouse_connected = false,
        .output_type = SYSINFO_OUTPUT_EMULATOR,
        .max_spi_clock_mhz = 10,       // same as the Pico 2; sets the SDL rate limit
    };
}
