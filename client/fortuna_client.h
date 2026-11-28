// Fortuna host client library: builds SPI command bytes and parses the bytes
// the card sends back (doc/protocol.md). It knows nothing about transport:
// sending and receiving over SPI (mode 3) is up to the caller.
//
// Command builders fill buf (at most max bytes) and return the number of
// bytes written, or -1 if buf is too small.
//
// Commands are added as the card implements them.
#pragma once

#include <stddef.h>
#include <stdint.h>

#define FC_PROTOCOL_VERSION 1
#define FC_EVENT_MAX_SIZE 19   // the info event

// ---- Commands ------------------------------------------------------------

// Info query (0x00). The card answers with an FC_EV_INFO event.
int fc_info(uint8_t *buf, size_t max);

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
    uint8_t max_spi_clock_mhz;
} FcInfo;

typedef struct {
    FcEventType type;
    bool pressed;
    uint8_t modifiers;     // bit 0 Shift, 1 Ctrl, 2 Alt, 3 Super
    union {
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
