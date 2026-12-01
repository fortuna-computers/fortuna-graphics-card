// CRC-32 (IEEE 802.3, as zlib), for the checksums of the stored blobs.
#pragma once

#include <stddef.h>
#include <stdint.h>

uint32_t config_crc32(const uint8_t *data, size_t n);
