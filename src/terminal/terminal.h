// Terminal module (final): a VT220/xterm terminal on the framebuffer, for
// the UART (doc/modules/terminal.md). libvterm parses what the remote
// computer sends and keeps the screen; the terminal draws only the cells it
// reports changed, moves pixels for scrolls, and turns keys into the bytes
// xterm would send. Runs on Core 0, called from the communication module.
#pragma once

#include "framebuffer/framebuffer.h"
#include "input/input_core.h"

#include <stddef.h>
#include <stdint.h>

// Where the terminal sends bytes for the remote computer: keys typed and
// answers to its queries (UART TX).
typedef void (*TerminalWrite)(const uint8_t *data, size_t n);

// Switches the output to 640x480 single buffer, clears it and starts
// libvterm with the default font (fortuna, 7x14: 91x34 cells), then sends a
// size report (ESC [ 8 ; rows ; cols t). Returns false, after logging why,
// if the mode or libvterm's memory can't be had; the terminal stays stopped.
bool terminal_start(Framebuffer *fb, TerminalWrite write);

// Frees libvterm; the framebuffer is left as it is. Nothing to do when not
// started.
void terminal_stop(void);

bool terminal_running(void);

// Bytes from the remote computer (UART RX), in any chunks: escape sequences
// may be split anywhere. Draws what changed before returning.
void terminal_receive(const uint8_t *data, size_t n);

// A keyboard or mouse event from the input module. Key presses become bytes
// for the remote computer; key releases are ignored. The last key pressed
// repeats while held (terminal_poll). Mouse events go to libvterm as the cell
// under the pointer (task 9.6): it reports them only while the remote program
// has turned xterm mouse reporting on, in the encoding it asked for.
void terminal_input(const InputEvent *ev);

// Call every loop: repeats the key held (after 30 VSyncs, then every 2) and
// blinks the cursor and blinking text every half second (30 VSyncs).
void terminal_poll(void);

// Setup-menu options (task 9.10 will offer them). Defaults: double strike,
// thirds, visual bell.
typedef enum {
    TERMINAL_BOLD_BRIGHT,        // the bright version of colors 0-7
    TERMINAL_BOLD_SHIFT,         // drawn twice, shifted 1 pixel right
    TERMINAL_BOLD_SHIFT_DOWN,    // drawn twice, shifted 1 pixel right and down
} TerminalBold;

typedef enum {
    TERMINAL_ITALIC_OFF,
    TERMINAL_ITALIC_HALVES,      // top half shifted 1 pixel right
    TERMINAL_ITALIC_THIRDS,      // middle third 1 pixel, top third 2 pixels
} TerminalItalic;

typedef enum {
    TERMINAL_BELL_VISUAL,        // the screen inverted for 100 ms
    TERMINAL_BELL_AUDIBLE,       // output_bell: the buzzer
} TerminalBell;

// Take effect on the cells drawn from then on (a running terminal redraws
// the whole screen).
void terminal_set_bold(TerminalBold style);
void terminal_set_italic(TerminalItalic style);
void terminal_set_bell(TerminalBell style);
