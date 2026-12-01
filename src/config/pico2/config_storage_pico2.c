// Pico 2's settings storage: the last 4 KB sector of the flash. The settings
// area is at the start of the sector, the monitors area in its last 128
// bytes, so new settings can grow without meeting it. Each blob is stored
// behind its size (u16, little-endian); an erased area reads 0xFFFF and
// means nothing stored. Flash is erased a sector at a time, so a write keeps
// the other area by programming it back. Writing stops execution from flash
// on both cores (flash_safe_execute pauses Core 1, the video, for the ~50 ms
// of the erase), so the monitor may blink once on a save.
#include "config/config_storage.h"

#include <hardware/flash.h>
#include <pico/flash.h>
#include <stdio.h>
#include <string.h>

enum {
    OFFSET = PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE,   // from the start of flash
    SIZE_BYTES = 2,
    MONITORS_AREA = 128,                                   // bytes at the sector's end
    MONITORS_START = FLASH_SECTOR_SIZE - MONITORS_AREA,    // within the sector
    LAST_PAGE = FLASH_SECTOR_SIZE - FLASH_PAGE_SIZE,
    SETTINGS_PAGES = (SIZE_BYTES + CONFIG_STORAGE_MAX + FLASH_PAGE_SIZE - 1) / FLASH_PAGE_SIZE,
};

static_assert((int)SIZE_BYTES + (int)CONFIG_MONITORS_MAX <= (int)MONITORS_AREA);
static_assert(SETTINGS_PAGES * FLASH_PAGE_SIZE <= LAST_PAGE);   // the areas never share a page
static_assert(MONITORS_START >= LAST_PAGE);

static const uint8_t *area_start(ConfigArea area)
{
    const uint8_t *sector = (const uint8_t *)(XIP_BASE + OFFSET);
    return area == CONFIG_AREA_MONITORS ? sector + MONITORS_START : sector;
}

static const char *area_name(ConfigArea area)
{
    return area == CONFIG_AREA_MONITORS ? "monitors" : "settings";
}

size_t config_storage_read(ConfigArea area, uint8_t *buf, size_t max)
{
    const uint8_t *start = area_start(area);
    size_t size = start[0] | (size_t)start[1] << 8;
    if (size == 0xFFFF)
        return 0;   // erased: never written
    if (size > max || size > config_storage_max(area)) {
        fprintf(stderr, "config: flash holds %zu bytes of %s, ignored\n", size, area_name(area));
        return 0;
    }
    memcpy(buf, start + SIZE_BYTES, size);
    return size;
}

// What gets programmed after the erase: the settings' pages at the start of
// the sector and the last page, with the monitors at its end; 0xFF elsewhere.
static uint8_t settings_pages[SETTINGS_PAGES * FLASH_PAGE_SIZE];
static uint8_t last_page[FLASH_PAGE_SIZE];

static void erase_and_program(void *param)
{
    (void)param;
    flash_range_erase(OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(OFFSET, settings_pages, sizeof settings_pages);
    flash_range_program(OFFSET + LAST_PAGE, last_page, sizeof last_page);
}

// The area's bytes as stored (size + blob), or all 0xFF for an erased one.
static void stored_copy(ConfigArea area, uint8_t *dst)
{
    const uint8_t *start = area_start(area);
    size_t size = start[0] | (size_t)start[1] << 8;
    if (size <= config_storage_max(area))
        memcpy(dst, start, SIZE_BYTES + size);
}

bool config_storage_write(ConfigArea area, const uint8_t *buf, size_t size)
{
    if (size > config_storage_max(area))
        return false;
    memset(settings_pages, 0xFF, sizeof settings_pages);
    memset(last_page, 0xFF, sizeof last_page);
    uint8_t *dst[CONFIG_AREA_COUNT] = {
        [CONFIG_AREA_SETTINGS] = settings_pages,
        [CONFIG_AREA_MONITORS] = last_page + (MONITORS_START - LAST_PAGE),
    };
    ConfigArea other = area == CONFIG_AREA_SETTINGS ? CONFIG_AREA_MONITORS : CONFIG_AREA_SETTINGS;
    stored_copy(other, dst[other]);   // kept as it is
    dst[area][0] = (uint8_t)size;
    dst[area][1] = (uint8_t)(size >> 8);
    memcpy(dst[area] + SIZE_BYTES, buf, size);
    int rc = flash_safe_execute(erase_and_program, nullptr, 1000);
    if (rc != PICO_OK) {
        fprintf(stderr, "config: flash write failed (%d)\n", rc);
        return false;
    }
    printf("config: %s written to flash at 0x%x\n", area_name(area),
           (unsigned)(OFFSET + (area == CONFIG_AREA_MONITORS ? MONITORS_START : 0)));
    return true;
}
