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

// The UART is a second TCP port carrying the raw serial bytes both ways (no
// framing), e.g. for fortuna-term --tcp localhost:5551.
#define COMM_UART_DEFAULT_PORT 5551
#define COMM_UART_DEFAULT_BAUD 115200u

// The bench host's default SPI clock (fortuna-host --spi), so the emulator
// runs at the speed the card is used at.
#define COMM_SDL_DEFAULT_SPI_HZ 1200000u   // the card's advertised maximum

// Call before comm_init. timing: run at the Pico's speed (on by default):
// each SPI message takes as long as spi_hz would, UART bytes arrive at
// uart_baud (8N1), and drawing takes as long as the Pico would (a cost per
// pixel). Off: everything at PC speed.
void comm_sdl_configure(uint16_t port, bool timing, uint32_t spi_hz, uint16_t uart_port,
                        uint32_t uart_baud);
