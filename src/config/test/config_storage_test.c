// Test emulator's settings storage: RAM, starting empty, one blob per area.
#include "config/config_storage.h"
#include "config_storage_test.h"

#include <stdio.h>
#include <string.h>

static struct {
    uint8_t bytes[CONFIG_STORAGE_MAX];
    size_t size;
} blobs[CONFIG_AREA_COUNT];
static int writes;

size_t config_storage_read(ConfigArea area, uint8_t *buf, size_t max)
{
    size_t n = blobs[area].size < max ? blobs[area].size : max;
    memcpy(buf, blobs[area].bytes, n);
    return n;
}

bool config_storage_write(ConfigArea area, const uint8_t *buf, size_t size)
{
    writes++;
    if (size > config_storage_max(area)) {
        fprintf(stderr, "config: %zu bytes don't fit the %zu of storage area %d\n", size,
                config_storage_max(area), (int)area);
        return false;
    }
    memcpy(blobs[area].bytes, buf, size);
    blobs[area].size = size;
    return true;
}

const uint8_t *config_storage_test_blob(ConfigArea area, size_t *size)
{
    *size = blobs[area].size;
    return blobs[area].bytes;
}

void config_storage_test_set(ConfigArea area, const uint8_t *data, size_t size)
{
    size_t max = config_storage_max(area);
    blobs[area].size = size < max ? size : max;
    if (blobs[area].size > 0)
        memcpy(blobs[area].bytes, data, blobs[area].size);
}

int config_storage_test_writes(void)
{
    return writes;
}
