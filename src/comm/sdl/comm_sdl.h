// SDL visual emulator extras on top of comm.h.
//
// The emulator listens on TCP; the host connects (one host at a time). Every
// message, both ways, is: type (1 byte), payload length (16 bits, little
// endian), payload.
//
//   host -> card  0x00 SPI    MOSI bytes
//   card -> host  0x00 SPI    MISO bytes, as many as the MOSI bytes received
//                 0x01 IRQ    1 byte: interrupt pin level (0/1)
//                 0x02 BUSY   1 byte: busy pin level (0/1)
//                 0x03 VSYNC  no payload (once VSync exists, task 3)
//
// Pin levels are sent when the host connects and whenever they change.
#pragma once

#include <stdint.h>

enum {
    COMM_TCP_SPI = 0x00,
    COMM_TCP_IRQ = 0x01,
    COMM_TCP_BUSY = 0x02,
    COMM_TCP_VSYNC = 0x03,
};

#define COMM_TCP_DEFAULT_PORT 5550

// Call before comm_init. rate_limit: delay each SPI reply as long as the
// real SPI clock would take (on by default).
void comm_sdl_configure(uint16_t port, bool rate_limit);
