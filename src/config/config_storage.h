// Configuration storage virtual module (doc/modules/config-storage.md): keeps
// one small blob of bytes across power-offs. One implementation per platform,
// chosen at build time: flash on the Pico 2 (pico2/), a file on the SDL
// emulator (file/), localStorage on the web page (wasm/), RAM in the test
// emulator (test/). What the bytes mean is config.c's business.
#pragma once

#include <stddef.h>
#include <stdint.h>

enum { CONFIG_STORAGE_MAX = 256 };   // the largest blob a backend keeps

// Copies the stored blob into buf (at most max bytes) and returns its size;
// 0 when nothing is stored or it can't be read (logged).
size_t config_storage_read(uint8_t *buf, size_t max);

// Replaces the stored blob (size <= CONFIG_STORAGE_MAX). Returns false, after
// logging why, when the write failed.
bool config_storage_write(const uint8_t *buf, size_t size);
