// Test emulator's settings storage: a blob per area in RAM the tests can
// look at, fill and damage.
#pragma once

#include "config/config_storage.h"

#include <stddef.h>
#include <stdint.h>

// The area's stored blob (size 0 = nothing stored).
const uint8_t *config_storage_test_blob(ConfigArea area, size_t *size);

// Replaces the area's blob, as if a write had happened before power-off.
void config_storage_test_set(ConfigArea area, const uint8_t *blob, size_t size);

// How many times config_storage_write was called, in all areas.
int config_storage_test_writes(void);
