# Communication module (SPI and UART, virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [done](../tasks-done.md) section 1.

- SPI for graphics mode (commands); UART for terminal mode.
- Includes the card's responses. Flow control via the busy pin.
- Pins (12, two rows of six): 2 power, 2 UART, 4 SPI, 1 busy (card signals its command queue is nearly full; the host pauses sending), 1 resync (a pulse makes the card discard any partial command and wait for a new opcode), 1 interrupt (card tells the host an event or response is ready), 1 VSync (host knows when the frame finished).
- No reset pin for now. Busy pin: high = busy, low = ready (the card holds it high from `comm_init` until its first poll, so the host waits; before that a 10 kΩ pull-up to 3.3 V on the board keeps it high; the interrupt pin has the same pull-up, so it reads "no events" while booting). Interrupt pin: active low (low while events are pending). Resync pin: active low, the card pulls it up and acts on the falling edge. VSync: the VGA VSYNC signal itself.
- Resync: every byte received before the pulse that hasn't run yet is dropped, including a command cut off halfway (an upload in progress fails and its slot is freed); bytes after the pulse are kept. The event queue and a pending swap are not touched.
- SPI mode 3 (clock idles high, data sampled on the rising edge). Not mode 0: the RP2350's SPI block in peripheral mode needs CS raised between bytes in mode 0 (see DECISIONS.md).
- Pico 2 pins: SPI0 peripheral, GP2 SCK, GP3 TX (host MISO), GP4 RX (host MOSI), GP5 CSn; GP6 interrupt, GP12 resync, GP13 busy; VSync = VGA VSYNC (GP17).
- UART default: 115200 baud, 8N1 (8 data bits, no parity, 1 stop bit); speed can be changed in the setup menu.
- Maximum SPI clock: reported by each card in the info query (in kHz); 1.2 MHz on the Pico 2 and the emulators, since drawing keeps up with the link up to about 1.7 MHz (see DECISIONS.md).
- Two connectors: a dedicated serial header with the standard 6-pin FTDI cable layout, so the cable plugs straight in (the only way to the terminal; only TX, RX and power are used, no flow control), and the 10-pin host connector J3 (SPI, the host pins and power; no UART).
- SPI receive queue: 8 KB by default, configurable at build time through a CMake parameter. The busy pin goes high when the queue reaches about 75%, leaving margin for bytes already in flight, and while a defragment (0xF4) waits or runs.
- Event queue: a byte ring, events back to back, 8 KB by default (`FORTUNA_EVENT_QUEUE_BYTES`, CMake). When an event doesn't fit, the oldest events are dropped to make room (in GUI mode, never an Expose).

## Related

- Wire protocol, opcodes and event format: [protocol.md](../protocol.md)
- Emulator transports: [overview.md § Emulators](../overview.md#emulators)
