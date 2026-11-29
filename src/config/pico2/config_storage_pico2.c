// Pico 2's settings storage: the last 4 KB sector of the flash. The blob is
// stored behind its size (u16, little-endian); an erased sector reads 0xFFFF
// and means nothing stored. Writing stops execution from flash on both cores
// (flash_safe_execute pauses Core 1, the video, for the ~50 ms of the erase),
// so the monitor may blink once on a save.
#include "config/config_storage.h"

#include <hardware/flash.h>
#include <pico/flash.h>
#include <stdio.h>
#include <string.h>

enum {
    OFFSET = PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE,   // from the start of flash
    SIZE_BYTES = 2,
};

static_assert(SIZE_BYTES + CONFIG_STORAGE_MAX <= FLASH_SECTOR_SIZE);

size_t config_storage_read(uint8_t *buf, size_t max)
{
    const uint8_t *sector = (const uint8_t *)(XIP_BASE + OFFSET);
    size_t size = sector[0] | (size_t)sector[1] << 8;
    if (size == 0xFFFF)
        return 0;   // erased: never written
    if (size > max || size > CONFIG_STORAGE_MAX) {
        fprintf(stderr, "config: flash holds %zu bytes of settings, ignored\n", size);
        return 0;
    }
    memcpy(buf, sector + SIZE_BYTES, size);
    return size;
}

// Whole flash pages: the size, the blob, 0xFF after it.
static uint8_t page_data[(SIZE_BYTES + CONFIG_STORAGE_MAX + FLASH_PAGE_SIZE - 1)
                         / FLASH_PAGE_SIZE * FLASH_PAGE_SIZE];

static void erase_and_program(void *param)
{
    (void)param;
    flash_range_erase(OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(OFFSET, page_data, sizeof page_data);
}

bool config_storage_write(const uint8_t *buf, size_t size)
{
    if (size > CONFIG_STORAGE_MAX)
        return false;
    memset(page_data, 0xFF, sizeof page_data);
    page_data[0] = (uint8_t)size;
    page_data[1] = (uint8_t)(size >> 8);
    memcpy(page_data + SIZE_BYTES, buf, size);
    int rc = flash_safe_execute(erase_and_program, nullptr, 1000);
    if (rc != PICO_OK) {
        fprintf(stderr, "config: flash write failed (%d)\n", rc);
        return false;
    }
    printf("config: settings written to flash at 0x%x\n", (unsigned)OFFSET);
    return true;
}
