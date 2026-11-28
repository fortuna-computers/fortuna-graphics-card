// The input step's playground: one shape on a black screen that the card's
// keyboard and mouse control, so keys, modifiers, clicks, drags and the wheel
// can be tried by hand. The host does the work, as a game would: it reads the
// card's events, updates the shape and sends the drawing commands.
//
//   arrows        move while held (Shift: slowly); the card doesn't repeat
//                 keys in graphics mode, so this shows press and release
//   Space         next color          Tab    rectangle / circle
//   left drag     move it (a white frame shows while dragging)
//   right click   next color          wheel  bigger / smaller
//   Esc           end the step
#pragma once

#include "fortuna_client.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    double x, y;           // shape center
    uint16_t radius;       // circle radius, or half the square's side
    uint8_t color;
    bool circle;
    int16_t width, height; // screen
    uint8_t arrows;        // arrow keys held, one bit each
    bool slow;             // Shift held
    bool dragging;
    int16_t grab_dx, grab_dy;   // pointer minus center when the drag began
    bool quit;             // Esc pressed
    bool dirty;            // the screen needs redrawing
    bool drawn;            // something is on screen (else clear it first)
    int16_t box_x, box_y;  // area drawn last time, to erase
    uint16_t box_size;
} Playground;

void playground_init(Playground *p, int16_t width, int16_t height);

// Updates the shape for one event from the card.
void playground_event(Playground *p, const FcEvent *ev);

// Moves the shape for the arrows held during `seconds`.
void playground_tick(Playground *p, double seconds);

// Commands that bring the screen up to date (erase the old shape, draw the
// new one); 0 when nothing changed, -1 if buf is too small (128 bytes do).
int playground_draw(Playground *p, uint8_t *buf, size_t max);
