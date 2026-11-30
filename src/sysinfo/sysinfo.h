// System information virtual module: the platform-dependent data for the info
// query (protocol.md § Info). One implementation per platform, chosen at build
// time.
#pragma once

#include <stdint.h>

// Bits of resolutions_single / resolutions_double (bit r = FbResolution r).
enum {
    SYSINFO_RES_640X480 = 1 << 0,
    SYSINFO_RES_640X240 = 1 << 1,
    SYSINFO_RES_320X240 = 1 << 2,
};

enum {
    SYSINFO_OUTPUT_VGA = 0,
    SYSINFO_OUTPUT_DVI = 1,
    SYSINFO_OUTPUT_EMULATOR = 2,
};

typedef struct {
    uint32_t total_memory;        // bytes
    uint32_t available_memory;    // bytes, all free memory
    uint32_t largest_free_block;  // bytes, the biggest upload that fits
    uint8_t resolutions_single;   // SYSINFO_RES_* bits
    uint8_t resolutions_double;
    bool keyboard_connected;
    bool mouse_connected;
    uint8_t output_type;          // SYSINFO_OUTPUT_*
    uint16_t max_spi_clock_khz;
} SysInfo;

void sysinfo_get(SysInfo *info);

// Where the RAM goes, for the RAM map (Ctrl+Shift+F12, src/memmap/).
// program + stacks + heap = total.
typedef struct {
    uint32_t total;       // the whole RAM, bytes
    uint32_t program;     // static data and bss
    uint32_t stacks;      // both cores' stacks
    uint32_t heap;        // what malloc can hand out, in all
    uint32_t heap_used;   // malloc'd now; 0 where the platform can't measure
                          // it (the emulators)
} SysMemory;

void sysinfo_memory(SysMemory *memory);
