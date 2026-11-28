// Test emulator transport: in-process calls, single thread.
#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm/comm_lock.h"
#include "comm_test.h"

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

void comm_test_transfer(const uint8_t *tx, uint8_t *rx, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        uint8_t miso = comm_spi_exchange(tx[i]);
        if (rx != nullptr)
            rx[i] = miso;
    }
    comm_core_run();
}
