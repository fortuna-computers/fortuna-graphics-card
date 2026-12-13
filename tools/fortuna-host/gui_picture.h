// The skeleton's GUI-mode picture as SPI commands (tasks 17.3, 17.4): a desktop
// on the root, two overlapping windows with frames (title bar and border,
// window 2's given by set insets after it was drawn) and a popup, each drawn
// with shapes that reach past its edges (the card clips them to the part
// drawn into and to what shows), then a small window created and destroyed,
// and the root and window 1 repainted as a host would on the Exposes; last,
// two small windows the card places (cascade, task 17.5), a label in
// window 2 cut at its box by set clip (0x9A, task 17.12), and a
// double-buffered window drawn off screen, scrolled and swapped in (0x9B,
// 0x2E, 0x9C; protocol version 5). It ends with that swap, so the card
// runs commands sent after it only after the next VSync.
// Shared by the host skeleton (sends it to the card in GUI mode) and
// tests/test_skeleton (runs it through the test emulator and compares it
// with tests/reference/skeleton_gui.png).
#pragma once

#include <stddef.h>
#include <stdint.h>

// The double-buffered window (0x9B) at the end of the picture, which the
// skeleton's game step animates: outer rectangle, framed like the others
// (client area 254 x 97 at (363, 42)).
enum { GUI_PICTURE_GAME = 20, GUI_PICTURE_GAME_X = 360, GUI_PICTURE_GAME_Y = 24,
       GUI_PICTURE_GAME_W = 260, GUI_PICTURE_GAME_H = 118 };

// Fills buf with the commands, to be sent right after entering GUI mode at
// 640x480; returns the byte count, or -1 if buf is too small (4 KB is
// plenty: about 2.4 KB).
int gui_picture_build(uint8_t *buf, size_t max);
