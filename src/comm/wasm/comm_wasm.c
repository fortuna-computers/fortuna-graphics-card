// WebAssembly transport: the page's JavaScript plays the host and calls the
// exported functions (see Module.fortunaTransfer in platforms/wasm/shell.html).
// Single thread; the base is comm/direct/comm_direct.c.
#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm/rx_queue.h"

#include <emscripten.h>
#include <stdint.h>
#include <stdio.h>

// One full-duplex SPI transfer of n bytes (tx and rx point into the wasm
// heap), then the card runs the commands that arrived.
EMSCRIPTEN_KEEPALIVE void comm_wasm_transfer(const uint8_t *tx, uint8_t *rx, int n)
{
    for (int i = 0; i < n; i++)
        rx[i] = comm_spi_exchange(tx[i]);
    comm_core_run();
}

EMSCRIPTEN_KEEPALIVE int comm_wasm_busy(void)
{
    return comm_busy();
}

EMSCRIPTEN_KEEPALIVE int comm_wasm_irq(void)
{
    return comm_irq();
}

// The page's Resync button: a pulse on the resync pin.
EMSCRIPTEN_KEEPALIVE void comm_wasm_resync(void)
{
    comm_resync();
    comm_core_run();
}

// Bytes received but not run yet (a command waiting for the rest).
EMSCRIPTEN_KEEPALIVE int comm_wasm_queued(void)
{
    return (int)rxq_count();
}

// UART: the page's text field sends bytes to the card...
EMSCRIPTEN_KEEPALIVE void comm_wasm_uart_send(const uint8_t *data, int n)
{
    comm_uart_received(data, (size_t)n);
    comm_core_run();
}

// ... and the card's bytes go to Module.fortunaUartOut (shell.html).
EM_JS(void, page_uart_out, (const uint8_t *data, int n), {
    if (Module.fortunaUartOut)
        Module.fortunaUartOut(HEAPU8.slice(data, data + n));
})

void comm_uart_write(const uint8_t *data, size_t n)
{
    page_uart_out(data, (int)n);
}

// The page's UART has no line to pace.
bool comm_uart_set_baud(uint32_t baud)
{
    printf("comm: UART speed %lu (no line to pace)\n", (unsigned long)baud);
    return true;
}
