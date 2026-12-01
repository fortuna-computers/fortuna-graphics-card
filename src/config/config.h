// Configuration module (doc/modules/config-storage.md): the terminal's
// settings saved across power-offs, in a versioned, checksummed format kept
// by config_storage (the platform's flash, file or browser storage).
//
// The format: "FCFG", version (u16), payload size (u16), payload, CRC-32 of
// everything before it; numbers little-endian. The payload holds the
// fields in a fixed order; new fields are only ever appended, so a newer
// firmware reads an older payload's fields and leaves the rest alone.
#pragma once

#include "terminal/terminal.h"

// Reads the stored settings into *out. Fields the stored version doesn't
// have keep what *out holds, and so does everything when nothing is stored
// or the blob is damaged (bad checksum, logged): pass the defaults in.
// Returns whether stored settings were read. Values are not range-checked:
// terminal_set_settings does that.
bool config_load(TerminalSettings *out);

// Stores the settings, unless they equal the ones config_load read (or the
// defaults it was given when nothing was stored) or the last ones saved:
// flash is written only when something changed. Returns false when the
// write failed (logged).
bool config_save(const TerminalSettings *settings);

// ---- Aspect ratio per monitor (task 14.5) ---------------------------------------
//
// The setup menu's aspect ratio choice for each monitor it was made on, so a
// card moved between monitors starts each with its own. A monitor is known
// by its EDID maker and product codes: every unit of a model has the same
// panel. The 12 most recently chosen are kept, in the monitors storage area
// (the end of the block). Format: "FMON", version (u16), count (u8), then
// per monitor maker (3 ASCII letters), product (u16) and aspect (u8,
// OutputAspect), most recent first, and a CRC-32 of everything before it;
// numbers little-endian.

enum { CONFIG_MONITORS = 12 };

typedef struct {
    char maker[4];      // EDID's three-letter PNP id, NUL-terminated
    uint16_t product;
} MonitorId;

// The choice saved for this monitor; false when it has none (Auto). The
// list is read from storage on the first call (a damaged one is logged and
// treated as empty).
bool config_monitor_aspect(const MonitorId *monitor, OutputAspect *out);

// Saves the choice for this monitor, first in the list (the 13th drops
// out); automatic = true removes it instead. Storage is written only when
// the list changed. Returns false when the write failed (logged).
bool config_save_monitor_aspect(const MonitorId *monitor, bool automatic, OutputAspect aspect);
