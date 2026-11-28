// WebAssembly transport: the page's JavaScript plays the host and calls the
// exported functions (see Module.fortunaTransfer in platforms/wasm/shell.html).
// Single thread, like the test emulator.
#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm/comm_lock.h"

#include <emscripten.h>
#include <stdint.h>

bool comm_init(void)
{
    comm_core_reset();
    return true;
}

void comm_poll(void)
{
    comm_core_run();
}

void comm_stop(void)
{
}

void comm_lock(void)
{
}

void comm_unlock(void)
{
}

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
