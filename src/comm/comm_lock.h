// Lock around the event queue, which has several producers (the dispatcher,
// later the input module on the other core) and one consumer (the transport,
// e.g. the SPI interrupt). Implemented by each platform's comm transport:
// interrupts off + spin lock on the Pico, a mutex in the SDL emulator, nothing
// in the single-threaded test and WebAssembly builds.
#pragma once

void comm_lock(void);
void comm_unlock(void);
