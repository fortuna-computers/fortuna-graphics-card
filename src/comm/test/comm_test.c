// Test emulator transport: the test calls in directly (base in
// comm/direct/comm_direct.c).
#include "comm/comm_core.h"
#include "comm_test.h"

void comm_test_transfer(const uint8_t *tx, uint8_t *rx, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        uint8_t miso = comm_spi_exchange(tx[i]);
        if (rx != nullptr)
            rx[i] = miso;
    }
    comm_core_run();
}
