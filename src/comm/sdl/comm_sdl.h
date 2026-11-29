// SDL visual emulator extras on top of comm.h.
//
// The emulator listens on TCP; the host connects (one host at a time). Every
// message, both ways, is: type (1 byte), payload length (16 bits, little
// endian), payload.
//
//   host -> card  0x00 SPI     MOSI bytes
//                 0x01 RESYNC  no payload: a pulse on the resync pin
//   card -> host  0x00 SPI     MISO bytes, as many as the MOSI bytes received
//                 0x01 IRQ     1 byte: interrupt asserted (1) or not (0)
//                 0x02 BUSY    1 byte: busy asserted (1) or not (0)
//                 0x03 VSYNC   no payload: vertical blanking started
//
// Pin levels say whether the signal is asserted, whatever the Pico's
// electrical level (its interrupt pin is active low). They are sent when the
// host connects and whenever they change. VSYNC is sent once per frame of
// the output (about 60 Hz), at most a millisecond late.
#pragma once

#include <stdint.h>

enum {
    COMM_TCP_SPI = 0x00,
    COMM_TCP_RESYNC = 0x01,   // host -> card
    COMM_TCP_IRQ = 0x01,      // card -> host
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
