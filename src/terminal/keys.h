// Keys to bytes for the remote computer: special keys (arrows, function
// keys, keypad...) go to libvterm by USB HID code, so it follows the modes
// the remote program set (application cursor keys, application keypad);
// printable characters come from the keyboard layout (the event's ch).
#pragma once

#include "input/input_core.h"

#include <vterm.h>

// Hands a key press to libvterm, which writes the bytes to its output
// callback. Releases and keys that produce nothing (modifiers alone) are
// ignored.
void keys_press(VTerm *vt, const InputEvent *ev);

// Whether holding the key repeats it: everything but the modifiers and the
// lock keys (Caps, Num, Scroll).
bool keys_repeats(uint8_t hid);

// The event's modifiers as libvterm's (Super has no xterm encoding: dropped).
VTermModifier keys_modifiers(uint8_t mods);
