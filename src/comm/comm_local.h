// A host inside the card: the demo's built-in window manager (GUI page)
// builds its commands with the client library and runs them here, through
// the same dispatcher and command table as SPI bytes, and reads the event
// stream back. Only while the demo owns the card (0xF0): the SPI side then
// gets no bytes run and no events (it reads idle), so the two never mix.
#pragma once

#include <stddef.h>
#include <stdint.h>

// Runs whole commands at once. A command cut off at the end, or anything
// after a swap (0x2C, which can't wait for the VSync here), is dropped and
// logged.
void comm_local_send(const uint8_t *bytes, size_t n);

// Next byte of the event stream, as SPI would send it: 0xFF when idle.
uint8_t comm_local_event_byte(void);
