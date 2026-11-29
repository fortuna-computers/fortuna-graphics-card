// Test emulator transport: the test calls in directly (base in
// comm/direct/comm_direct.c).
#include "comm/comm_core.h"
#include "comm_test.h"

#include <string.h>

void comm_test_transfer(const uint8_t *tx, uint8_t *rx, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        uint8_t miso = comm_spi_exchange(tx[i]);
        if (rx != nullptr)
            rx[i] = miso;
    }
    comm_core_run();
}

// What the card wrote to the UART, until the test takes it.
enum { UART_TX_SIZE = 4096 };
static uint8_t uart_tx[UART_TX_SIZE];
static size_t uart_tx_len;

void comm_uart_write(const uint8_t *data, size_t n)
{
    for (size_t i = 0; i < n && uart_tx_len < UART_TX_SIZE; i++)
        uart_tx[uart_tx_len++] = data[i];
}

static uint32_t uart_baud = 115200;

bool comm_uart_set_baud(uint32_t baud)
{
    uart_baud = baud;
    return true;
}

uint32_t comm_test_uart_baud(void)
{
    return uart_baud;
}

void comm_test_uart_send(const uint8_t *data, size_t n)
{
    comm_uart_received(data, n);
    comm_core_run();
}

size_t comm_test_uart_take(uint8_t *dst, size_t max)
{
    size_t n = uart_tx_len < max ? uart_tx_len : max;
    memcpy(dst, uart_tx, n);
    memmove(uart_tx, uart_tx + n, uart_tx_len - n);
    uart_tx_len -= n;
    return n;
}
