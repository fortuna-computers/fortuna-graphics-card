// The skeleton: a fixed sequence of commands that exercises everything the
// card implements so far, printing what it sends and what comes back. Every
// task that adds a command extends it (CLAUDE.md), so running it against the
// emulator or the Pico shows the latest round.
#pragma once

#include "link.h"

// Returns false, after logging why, on the first step that fails.
bool skeleton_run(const Link *link);
