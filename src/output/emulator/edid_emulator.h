// The emulators' monitor for output_edid: a made-up 4:3 one, "Fortuna Emu"
// (maker FTN), or one that doesn't answer. Shared by the SDL, test and
// WebAssembly outputs.
#pragma once

// Whether the monitor answers (it does until told otherwise); call it before
// output_start. The SDL emulator's --no-edid, and the tests.
void edid_emulator_set_answers(bool answers);
