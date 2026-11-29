// Test-emulator extras on top of comm.h: the test plays the host.
#pragma once

#include <stddef.h>
#include <stdint.h>

// One full-duplex SPI transfer of n bytes: tx goes to the card, rx receives
// what the card sent back byte for byte (rx may be null). The card then runs
// the commands that arrived, so their responses show up in the next transfer,
// as on real hardware.
void comm_test_transfer(const uint8_t *tx, uint8_t *rx, size_t n);

// The test plays the remote computer on the UART: bytes sent to the card
// (then the card runs, as after a transfer) ...
void comm_test_uart_send(const uint8_t *data, size_t n);

// ... and the bytes the card sent back since the last call (up to max;
// more are kept for the next call). Returns how many.
size_t comm_test_uart_take(uint8_t *dst, size_t max);

// The last speed given to comm_uart_set_baud (115200 until then).
uint32_t comm_test_uart_baud(void);
