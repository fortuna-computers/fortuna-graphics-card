// Demo (command 0xF0, protocol.md § Special commands): an on-screen showcase
// and API reference that runs on the card itself, drawing straight into the
// framebuffer. A menu leads to sections of pages; the card's keyboard and
// mouse move between them. Once started it runs until the card is reset:
// the communication module stops running host commands and calls
// demo_step instead.
//
// Everything runs on Core 0, one frame per demo_step, so the single-threaded
// builds (WebAssembly, test emulator) can interleave it with the output.
#pragma once

#include "framebuffer/framebuffer.h"

// Starts the demo on fb. Only records the request: the first demo_step does
// the work (mode switches block until the output runs them, so they must
// happen on Core 0's loop). Calling it again while it runs does nothing.
void demo_start(Framebuffer *fb);

bool demo_running(void);

// Core 0's loop while the demo runs: handles the keyboard and mouse, draws
// one frame and asks for the swap. Returns at once while the last swap is
// still pending, so callers may call it as often as they like.
void demo_step(void);

// Stops the demo (tests only: on the card it runs until reset).
void demo_stop(void);
