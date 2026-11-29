// Test emulator's settings storage: a blob in RAM the tests can look at,
// fill and damage.
#pragma once

#include <stddef.h>
#include <stdint.h>

// The stored blob (size 0 = nothing stored).
const uint8_t *config_storage_test_blob(size_t *size);

// Replaces the stored blob, as if a write had happened before power-off.
void config_storage_test_set(const uint8_t *blob, size_t size);

// How many times config_storage_write was called.
int config_storage_test_writes(void);
