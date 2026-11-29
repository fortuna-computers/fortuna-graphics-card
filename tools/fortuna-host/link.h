// A link to the card: one full-duplex SPI transfer at a time, over real SPI
// (Linux spidev) or over TCP to the visual emulator. The rest of fortuna-host
// doesn't know which one it talks to.
#pragma once

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *name;
    // Sends n bytes and receives the n bytes the card sent back. Waits while
    // the card is busy, where the link sees the busy pin.
    bool (*transfer)(const uint8_t *tx, uint8_t *rx, size_t n);
    // Pulses the resync pin. Null when the link has no resync pin.
    bool (*resync)(void);
    // Waits for the start of the next vertical blanking. Null when the link
    // has no VSync pin.
    bool (*wait_vsync)(void);
    void (*close)(void);
} Link;

// Each returns false, after logging why, if the link cannot open.
bool link_spi_open(const char *device, uint32_t speed_hz, Link *link);
bool link_tcp_open(const char *address, Link *link);   // "host:port" or "host"
