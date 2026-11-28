// Test-emulator extras on top of comm.h: the test plays the host.
#pragma once

#include <stddef.h>
#include <stdint.h>

// One full-duplex SPI transfer of n bytes: tx goes to the card, rx receives
// what the card sent back byte for byte (rx may be null). The card then runs
// the commands that arrived, so their responses show up in the next transfer,
// as on real hardware.
void comm_test_transfer(const uint8_t *tx, uint8_t *rx, size_t n);
