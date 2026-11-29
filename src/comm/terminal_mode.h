// The card's two ways of working (overview.md § Operating flow): terminal
// mode (the UART drives a VT220 terminal) or graphics mode (SPI commands
// draw). Cards start in terminal mode; command 0x01 switches either way.
#pragma once

#include "framebuffer/framebuffer.h"

// Empties the image and font slots, gives their memory to the terminal and
// starts it (at the setup menu's resolution). On failure, logged, the card is
// left in graphics mode at 640x480 with the slot memory back.
bool terminal_mode_enter(Framebuffer *fb);

// Stops the terminal; the caller sets up graphics (mode switch, demo).
void terminal_mode_leave(void);

bool terminal_mode_active(void);
