// Pico 2 transport: SPI0 in peripheral mode, mode 3 (see doc/DECISIONS.md for
// why not mode 0), on GP2 SCK, GP3 TX (host MISO), GP4 RX (host MOSI), GP5
// CSn. The busy, interrupt, resync and VSync pins are not assigned yet.
//
// The interrupt handler exchanges bytes 1:1: for every byte read from the RX
// FIFO it writes the next event-stream byte to the TX FIFO. The TX FIFO starts
// with 8 idle bytes, so the host sees each card byte 8 byte times late, which
// the event stream doesn't mind.
#include "comm/comm.h"
#include "comm/comm_core.h"
#include "comm/comm_lock.h"

#include <hardware/gpio.h>
#include <hardware/irq.h>
#include <hardware/spi.h>
#include <pico/critical_section.h>

#include <stdatomic.h>
#include <stdio.h>

#define COMM_SPI spi0
enum {
    PIN_SCK = 2,
    PIN_TX = 3,
    PIN_RX = 4,
    PIN_CSN = 5,
    FIFO_DEPTH = 8,
    // The peripheral needs clk_peri >= 12 x SCK; this only sets the divider
    // used as controller and doesn't limit the host's clock.
    BAUD = 10 * 1000 * 1000,
};

static critical_section_t lock;
// Bumped by the interrupt, read and cleared by comm_poll.
static atomic_uint_least32_t tx_overruns;   // TX FIFO full: an event byte was lost
static atomic_uint_least32_t rx_overruns;   // RX FIFO overflowed: host bytes lost

void comm_lock(void)
{
    critical_section_enter_blocking(&lock);
}

void comm_unlock(void)
{
    critical_section_exit(&lock);
}

static void spi_irq_handler(void)
{
    spi_hw_t *hw = spi_get_hw(COMM_SPI);
    while (spi_is_readable(COMM_SPI)) {
        uint8_t miso = comm_spi_exchange((uint8_t)hw->dr);
        if (spi_is_writable(COMM_SPI))
            hw->dr = miso;
        else
            atomic_fetch_add_explicit(&tx_overruns, 1, memory_order_relaxed);
    }
    if (hw->ris & SPI_SSPRIS_RORRIS_BITS)
        atomic_fetch_add_explicit(&rx_overruns, 1, memory_order_relaxed);
    hw->icr = SPI_SSPICR_RTIC_BITS | SPI_SSPICR_RORIC_BITS;
}

bool comm_init(Framebuffer *fb)
{
    critical_section_init(&lock);
    if (!comm_core_init(fb))
        return false;

    spi_init(COMM_SPI, BAUD);
    spi_set_format(COMM_SPI, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    spi_set_slave(COMM_SPI, true);
    for (uint pin = PIN_SCK; pin <= PIN_CSN; pin++)
        gpio_set_function(pin, GPIO_FUNC_SPI);

    spi_hw_t *hw = spi_get_hw(COMM_SPI);
    for (int i = 0; i < FIFO_DEPTH; i++)
        hw->dr = 0xFF;

    // RX FIFO half full, or bytes sitting there with no new ones (timeout).
    hw->imsc = SPI_SSPIMSC_RXIM_BITS | SPI_SSPIMSC_RTIM_BITS | SPI_SSPIMSC_RORIM_BITS;
    irq_set_exclusive_handler(SPI0_IRQ, spi_irq_handler);
    irq_set_enabled(SPI0_IRQ, true);

    printf("comm: SPI0 peripheral, mode 3, GP2 SCK, GP3 TX, GP4 RX, GP5 CSn\n");
    return true;
}

static void report_overruns(atomic_uint_least32_t *counter, const char *what)
{
    uint32_t n = atomic_exchange_explicit(counter, 0, memory_order_relaxed);
    if (n > 0)
        fprintf(stderr, "comm: SPI %s (%lu times)\n", what, (unsigned long)n);
}

void comm_poll(void)
{
    comm_core_run();
    report_overruns(&tx_overruns, "TX FIFO full, event bytes lost");
    report_overruns(&rx_overruns, "RX FIFO overflowed, host bytes lost");
}

void comm_stop(void)
{
    irq_set_enabled(SPI0_IRQ, false);
    spi_deinit(COMM_SPI);
}
