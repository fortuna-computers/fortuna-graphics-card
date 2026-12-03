// A host inside the card: the demo's built-in window manager (GUI page)
// builds its commands with the client library and runs them here, through
// the same dispatcher and command table as SPI bytes, and reads the event
// stream back. Only while the demo owns the card (0xF0): the SPI side then
// gets no bytes run and no events (it reads idle), so the two never mix.
#pragma once

#include "input/input_core.h"

#include <stddef.h>
#include <stdint.h>

// Runs whole commands at once. A command cut off at the end, or anything
// after a swap (0x2C, which can't wait for the VSync here), is dropped and
// logged.
void comm_local_send(const uint8_t *bytes, size_t n);

// Next byte of the event stream, as SPI would send it: 0xFF when idle.
uint8_t comm_local_event_byte(void);

// The card's own keyboard and mouse, read by the demo, become events as
// they would for a host (GUI mode: tagged with their window, a press raises
// and focuses it), and so reach the event stream.
void comm_local_input(const InputEvent *ev);

// Whether the card is dragging or resizing a window (a left press on a move
// or resize zone, until the release or Esc): the demo then leaves Esc to
// the card, which cancels the drag or resize with it.
bool comm_local_dragging(void);
