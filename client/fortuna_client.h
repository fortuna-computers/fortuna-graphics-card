// Fortuna host client library: builds SPI command bytes and parses the bytes
// the card sends back (doc/protocol.md). It knows nothing about transport:
// sending and receiving over SPI (mode 3) is up to the caller.
//
// Command builders fill buf (at most max bytes) and return the number of
// bytes written, or -1 if buf is too small (or a pointer is null).
//
// Commands are added as the card implements them.
#pragma once

#include <stddef.h>
#include <stdint.h>

#define FC_PROTOCOL_VERSION 1
#define FC_EVENT_MAX_SIZE 20   // the info event

// ---- Commands ------------------------------------------------------------

// Info query (0x00). The card answers with an FC_EV_INFO event.
int fc_info(uint8_t *buf, size_t max);

// Mode switch (0x01): upper and lower nibble of the parameter byte.
typedef enum { FC_MODE_TERMINAL = 0, FC_MODE_SINGLE = 1, FC_MODE_DOUBLE = 2 } FcMode;
typedef enum {
    FC_RESOLUTION_640X480 = 0,
    FC_RESOLUTION_640X240 = 1,
    FC_RESOLUTION_320X240 = 2,
} FcResolution;

// Clears the screen. The card rejects a mode it doesn't support or has no
// memory for, keeping its mode: check with the info query. The resolution is
// ignored for the terminal mode.
int fc_mode_switch(uint8_t *buf, size_t max, FcMode mode, FcResolution resolution);

// Drawing (0x20-0x27). Coordinates are signed 16-bit: the card clips
// anything off-screen. Colors are palette indices (low 4 bits used today).

typedef struct {
    int16_t x;
    int16_t y;
} FcPoint;

typedef struct {
    int16_t x;
    int16_t y;
    uint8_t color;
} FcPixel;

int fc_clear(uint8_t *buf, size_t max, uint8_t color);
int fc_pixel(uint8_t *buf, size_t max, int16_t x, int16_t y, uint8_t color);
// count pixels, all the same color: 4 + 4 * count bytes.
int fc_pixels(uint8_t *buf, size_t max, const FcPoint *points, uint16_t count, uint8_t color);
// count pixels, each with its own color: 3 + 5 * count bytes.
int fc_pixels_colored(uint8_t *buf, size_t max, const FcPixel *pixels, uint16_t count);
// Both endpoints are drawn.
int fc_line(uint8_t *buf, size_t max, int16_t x0, int16_t y0, int16_t x1, int16_t y1,
            uint8_t color);
// Open polyline, or a filled polygon (closed automatically; the card draws
// nothing for more than 256 points): 5 + 4 * count bytes.
int fc_polyline(uint8_t *buf, size_t max, const FcPoint *points, uint16_t count,
                uint8_t color, bool filled);
// Radius 0 draws one pixel.
int fc_circle(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t radius,
              uint8_t color, bool filled);
// (x, y) is the top-left corner; width or height 0 draws nothing.
int fc_rect(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t width, uint16_t height,
            uint8_t color, bool filled);

// Swap buffers (0x2C): shows what was drawn, at the card's next VSync;
// commands sent after it run after the swap. In single-buffer mode it only
// waits for the VSync, so drawing right after it does not tear.
int fc_swap(uint8_t *buf, size_t max);

// Scroll (0x2E): moves the whole screen's contents by (dx, dy); positive dx
// moves them left, positive dy up. The exposed area gets color. Vertical
// scrolling is the fastest; horizontal is slower, an odd dx slower still.
int fc_scroll(uint8_t *buf, size_t max, int16_t dx, int16_t dy, uint8_t color);

// Mouse-motion events (0xF1): on or off (off when the card starts). Button
// events are always sent.
int fc_motion_events(uint8_t *buf, size_t max, bool on);

// Mouse pointer (0xF2): show or hide it. It shows by default whenever a mouse
// is connected; a hidden pointer stays hidden across mouse hot-plug and mode
// switches. The card moves it by itself, from the mouse; the image is fixed.
int fc_pointer(uint8_t *buf, size_t max, bool show);

// ---- Events --------------------------------------------------------------

typedef enum {
    FC_EV_KEYBOARD = 0,
    FC_EV_MOUSE_BUTTON = 1,
    FC_EV_MOUSE_MOTION = 2,
    FC_EV_INFO = 3,
    FC_EV_ECHO = 4,
    // Not from the card: a first byte of a type this library can't parse
    // (yet). One byte was consumed; the stream is probably out of sync.
    FC_EV_ERROR = 0xFF,
} FcEventType;

// Resolution bits (FcInfo.resolutions_single / resolutions_double).
enum {
    FC_RES_640X480 = 1 << 0,
    FC_RES_640X240 = 1 << 1,
    FC_RES_320X240 = 1 << 2,
};

// Mouse buttons (FcMouseButton.button; bit n of FcMouseMotion.buttons is
// button n). The wheel comes as presses of buttons 3 and 4, one per notch.
enum {
    FC_BUTTON_LEFT = 0,
    FC_BUTTON_RIGHT = 1,
    FC_BUTTON_MIDDLE = 2,
    FC_BUTTON_WHEEL_UP = 3,
    FC_BUTTON_WHEEL_DOWN = 4,
};

typedef struct {
    uint8_t hid;           // USB HID key code (modifier keys: 0xE0-0xE7)
    uint32_t ch;           // Unicode character from the card's layout, 0 = none
                           // (arrows, F1...); Ctrl/Alt/Super don't change it
} FcKey;

typedef struct {
    uint8_t button;        // FC_BUTTON_*
    uint16_t x, y;         // pointer position, framebuffer pixels
} FcMouseButton;

typedef struct {
    uint16_t x, y;         // pointer position after the move
    int16_t dx, dy;        // mouse movement (also at the screen edge, where the pointer stops)
    uint8_t buttons;       // held now, bit n = button n
} FcMouseMotion;

enum { FC_OUTPUT_VGA = 0, FC_OUTPUT_DVI = 1, FC_OUTPUT_EMULATOR = 2 };

typedef struct {
    uint8_t protocol_version;
    uint8_t mode;          // 0 terminal, 1 graphics single buffer, 2 double buffer
    uint8_t resolution;    // 0 640x480, 1 640x240, 2 320x240
    uint32_t total_memory;
    uint32_t available_memory;
    uint32_t largest_free_block;
    uint8_t resolutions_single;
    uint8_t resolutions_double;
    bool keyboard_connected;
    bool mouse_connected;
    uint8_t output_type;   // FC_OUTPUT_*
    uint16_t max_spi_clock_khz;
} FcInfo;

typedef struct {
    FcEventType type;
    bool pressed;
    uint8_t modifiers;     // bit 0 Shift, 1 Ctrl, 2 Alt, 3 Super
    union {
        FcKey key;         // FC_EV_KEYBOARD
        FcMouseButton mouse_button;   // FC_EV_MOUSE_BUTTON
        FcMouseMotion mouse_motion;   // FC_EV_MOUSE_MOTION
        FcInfo info;       // FC_EV_INFO
        uint8_t echo;      // FC_EV_ECHO
        uint8_t error_byte;   // FC_EV_ERROR
    };
} FcEvent;

// Collects the bytes of one event; feed it every byte received from the card.
typedef struct {
    uint8_t buf[FC_EVENT_MAX_SIZE];
    size_t len;
} FcParser;

void fc_parser_init(FcParser *p);

// Feeds one received byte. Returns true, filling *out, when it completes an
// event. Idle bytes (0xFF between events) are skipped.
bool fc_parser_feed(FcParser *p, uint8_t byte, FcEvent *out);
