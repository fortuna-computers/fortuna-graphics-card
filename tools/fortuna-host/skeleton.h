// The skeleton: a fixed sequence of commands that exercises everything the
// card implements so far, printing what it sends and what comes back. Every
// task that adds a command extends it (CLAUDE.md), so running it against the
// emulator or the Pico shows the latest round.
#pragma once

#include "link.h"

// Runs the sequence, the animations for animate_seconds each and the input
// step for input_seconds (0 skips them). Returns false, after logging why,
// on the first step that fails. Ends by switching the card back to terminal
// mode, where it starts.
bool skeleton_run(const Link *link, int animate_seconds, int input_seconds);
