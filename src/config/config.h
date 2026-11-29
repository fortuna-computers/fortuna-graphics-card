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
