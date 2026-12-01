// Configuration storage virtual module (doc/modules/config-storage.md): keeps
// two small blobs of bytes across power-offs, one per area. One
// implementation per platform, chosen at build time: flash on the Pico 2
// (pico2/), files on the SDL emulator (file/), localStorage on the web page
// (wasm/), RAM in the test emulator (test/). What the bytes mean is
// config.c's business.
#pragma once

#include <stddef.h>
#include <stdint.h>

typedef enum {
    CONFIG_AREA_SETTINGS,   // the setup menu's settings: the start of the block
    CONFIG_AREA_MONITORS,   // the aspect ratio per monitor: the end of the block
    CONFIG_AREA_COUNT,
} ConfigArea;

// The largest blob each area keeps.
enum {
    CONFIG_STORAGE_MAX = 256,
    CONFIG_MONITORS_MAX = 120,
};

static inline size_t config_storage_max(ConfigArea area)
{
    return area == CONFIG_AREA_MONITORS ? CONFIG_MONITORS_MAX : CONFIG_STORAGE_MAX;
}

// Copies the area's stored blob into buf (at most max bytes) and returns its
// size; 0 when nothing is stored or it can't be read (logged).
size_t config_storage_read(ConfigArea area, uint8_t *buf, size_t max);

// Replaces the area's blob (size <= config_storage_max(area)), leaving the
// other area as it is. Returns false, after logging why, when the write
// failed.
bool config_storage_write(ConfigArea area, const uint8_t *buf, size_t size);
