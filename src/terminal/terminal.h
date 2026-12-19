// Terminal module (final): a VT220/xterm terminal on the framebuffer, for
// the UART (doc/modules/terminal.md). libvterm parses what the remote
// computer sends and keeps the screen; the terminal draws only the cells it
// reports changed, moves pixels for scrolls, and turns keys into the bytes
// xterm would send. Runs on Core 0, called from the communication module.
#pragma once

#include "framebuffer/framebuffer.h"
#include "input/input_core.h"
#include "output/output.h"

#include <stddef.h>
#include <stdint.h>

// Where the terminal sends bytes for the remote computer: keys typed and
// answers to its queries (UART TX).
typedef void (*TerminalWrite)(const uint8_t *data, size_t n);

// Switches the output to the settings' resolution (single buffer), clears it
// and starts libvterm with the settings' font (by default 640x480 and
// fortuna 7x14: 91x34 cells), then sends a size report (ESC [ 8 ; rows ; cols t). Returns false, after logging why,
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
// Otherwise, or with Shift held, the card uses the left and middle buttons
// for copy and paste (task 9.12): a left drag selects (double click: words,
// triple click: lines), shown inverted, and copies on release to the card's
// clipboard; a middle click types the clipboard out (bracketed paste when
// the remote program asked for it). The highlight goes when a key is typed,
// a new selection starts, or the text under it changes.
// Ctrl+F12 opens the setup menu; while it is open the keys drive it, the
// mouse is ignored, and bytes from the UART still reach libvterm, drawn when
// the menu closes.
void terminal_input(const InputEvent *ev);

// Call every loop: repeats the key held (after 30 VSyncs, then every 2) and
// blinks the cursor and blinking text every half second (30 VSyncs).
void terminal_poll(void);

// Setup menu options (doc/modules/terminal.md). Ctrl+F12 opens the menu over
// the terminal; closing it saves the settings (config module) when they
// changed, and the terminal's first start reads them back.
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

// The cursor's shape until the remote program sets one (xterm's DECSCUSR).
typedef enum {
    TERMINAL_CURSOR_BLOCK,
    TERMINAL_CURSOR_UNDERLINE,
    TERMINAL_CURSOR_BAR,
} TerminalCursor;

typedef struct {
    uint8_t font;                // built-in font slot
    FbResolution resolution;     // single buffer, one output_resolutions() has
    uint32_t baud;               // UART speed (comm_uart_set_baud)
    TerminalCursor cursor;
    bool cursor_blink;
    TerminalBold bold;
    TerminalItalic italic;
    TerminalBell bell;
    uint8_t fg, bg;              // default text and background: card colors 0-15
    uint8_t gray;                // the card color gray (ANSI 8, mid grays) shows as
    uint8_t layout;              // keyboard layout: index into layouts[] (input/layout.h)
    uint8_t inset_rows;          // cells left empty at the top and at the bottom: 0-5
    uint8_t inset_cols;          // cells left empty at the left and at the right: 0-10
    OutputAspect aspect;         // the monitor's shape, for the whole card (output_set_aspect)
    bool aspect_auto;            // the setup menu's "Auto": terminal_set_settings takes
                                 // aspect from the monitor's EDID (not stored in the
                                 // settings area)
} TerminalSettings;

enum { TERMINAL_INSET_ROWS_MAX = 5, TERMINAL_INSET_COLS_MAX = 10 };

// Fortuna 7x14, 640x480, 115200 baud, blinking block, bold shifted right,
// italic in thirds, visual bell, white on black, gray shown sky blue, US
// keyboard, no insets, aspect ratio Auto (the monitor's shape from its EDID,
// 4:3 without one).
extern const TerminalSettings terminal_default_settings;

const TerminalSettings *terminal_settings(void);

// Takes new settings; fields out of range are logged and get their default.
// On a running terminal they show at once: a new font size or resolution
// restarts it (screen cleared, size report sent: the remote side learns the
// new size), new insets resize it in place (the text that still fits stays,
// size report sent), a new speed goes to the UART, the keyboard layout goes
// to the input module (in both modes), the aspect ratio to the output (in
// both modes; 16:9 before a restart, 4:3 after), the rest redraws the screen.
void terminal_set_settings(const TerminalSettings *settings);

// terminal_set_settings, then saves what took effect as the setup menu does
// when it closes: the aspect ratio for the monitor shown on (by its EDID),
// the rest in the settings area (config module; written only if changed).
// Graphics mode's setup menu saves through it too.
void terminal_save_settings(const TerminalSettings *settings);

// The aspect ratio the setup menu's Auto gives: the monitor's shape from
// its EDID, 4:3 without one.
OutputAspect terminal_auto_aspect(void);
