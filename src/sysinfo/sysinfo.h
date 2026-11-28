// System information virtual module: the platform-dependent data for the info
// query (protocol.md § Info). One implementation per platform, chosen at build
// time.
#pragma once

#include <stdint.h>

// Bits of resolutions_single / resolutions_double.
enum {
    SYSINFO_RES_640X480 = 1 << 0,
    SYSINFO_RES_640X240 = 1 << 1,
    SYSINFO_RES_320X240 = 1 << 2,
    SYSINFO_RES_ALL = SYSINFO_RES_640X480 | SYSINFO_RES_640X240 | SYSINFO_RES_320X240,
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
    uint8_t max_spi_clock_mhz;
} SysInfo;

void sysinfo_get(SysInfo *info);
