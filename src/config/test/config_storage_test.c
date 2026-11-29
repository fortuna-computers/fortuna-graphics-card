// Test emulator's settings storage: RAM, starting empty.
#include "config/config_storage.h"
#include "config_storage_test.h"

#include <stdio.h>
#include <string.h>

static uint8_t blob[CONFIG_STORAGE_MAX];
static size_t blob_size;
static int writes;

size_t config_storage_read(uint8_t *buf, size_t max)
{
    size_t n = blob_size < max ? blob_size : max;
    memcpy(buf, blob, n);
    return n;
}

bool config_storage_write(const uint8_t *buf, size_t size)
{
    writes++;
    if (size > sizeof blob) {
        fprintf(stderr, "config: %zu bytes don't fit the %zu of storage\n", size, sizeof blob);
        return false;
    }
    memcpy(blob, buf, size);
    blob_size = size;
    return true;
}

const uint8_t *config_storage_test_blob(size_t *size)
{
    *size = blob_size;
    return blob;
}

void config_storage_test_set(const uint8_t *data, size_t size)
{
    blob_size = size < sizeof blob ? size : sizeof blob;
    memcpy(blob, data, blob_size);
}

int config_storage_test_writes(void)
{
    return writes;
}
