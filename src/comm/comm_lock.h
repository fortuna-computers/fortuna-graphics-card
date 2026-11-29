// Lock around the event queue, which has producers on Core 0 (the dispatcher,
// the input events forwarded from Core 1) and one consumer (the transport,
// e.g. the SPI interrupt). Implemented by each platform's comm transport:
// interrupts off + spin lock on the Pico, a mutex in the SDL emulator, nothing
// in the single-threaded test and WebAssembly builds.
#pragma once

void comm_lock(void);
void comm_unlock(void);
