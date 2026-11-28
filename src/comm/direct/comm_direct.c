// Transport base shared by the single-threaded builds (test emulator,
// WebAssembly): the host calls into the card directly, so there is nothing
// to poll and no lock is needed. Each build adds its own transfer entry point
// (comm_test.c, comm_wasm.c).
#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm/comm_lock.h"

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
