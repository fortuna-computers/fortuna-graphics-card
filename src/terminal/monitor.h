// The monitor the card shows on, as its EDID tells (output_edid, read once),
// and its aspect ratio: the setup menu's choice saved for it (config.h,
// task 14.5) or Auto, from the EDID (task 14.2). Internal to the terminal,
// which owns the setup menu.
#pragma once

#include "terminal/terminal.h"

// First start: replaces the aspect ratio config_load gave (the one for
// monitors without EDID) with this monitor's saved choice, else Auto's.
// Logs the outcome.
void monitor_power_on_aspect(TerminalSettings *s);

// The aspect ratio Auto gives: from the EDID; 4:3 without one.
OutputAspect monitor_auto_aspect(void);

// The menu closed with s: saves s's aspect ratio choice for this monitor
// when it is known. Returns the settings to store in the settings area:
// their aspect ratio stays the one for monitors without EDID unless this
// monitor has none.
TerminalSettings monitor_save_choice(const TerminalSettings *s);
