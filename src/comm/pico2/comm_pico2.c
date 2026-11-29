// Pico 2 transport: SPI0 in peripheral mode, mode 3 (see doc/DECISIONS.md for
// why not mode 0), on GP2 SCK, GP3 TX (host MISO), GP4 RX (host MOSI), GP5
// CSn. Host pins: GP13 busy (high = busy, high from comm_init until the first
// comm_poll), GP6 interrupt (low while events are pending), GP12 resync
// (input with pull-up; a falling edge resyncs). VSync is the VGA VSYNC pin
// (GP17), driven by the output.
//
// The busy and interrupt pins follow comm_busy/comm_irq: the SPI interrupt
// updates them after each burst of bytes, comm_poll after running commands.
//
// The UART (terminal mode) is UART0 on GP0 TX and GP1 RX, 115200 8N1, no
// flow control (communication.md); its receive interrupt queues the bytes for
// the terminal.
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
#include <hardware/sync.h>
#include <hardware/uart.h>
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
    UART_TX_PIN = 0,
    UART_RX_PIN = 1,
    UART_BAUD = 115200,   // at start; the setup menu's speed comes with comm_uart_set_baud
    PIN_INT = 6,
    PIN_RESYNC = 12,
    PIN_BUSY = 13,
};

#define COMM_UART uart0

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

// Called with interrupts off on core 0 (in an interrupt, or comm_poll turns
// them off), so the SPI interrupt can't write a newer level in between.
static void update_pins(void)
{
    gpio_put(PIN_BUSY, comm_busy());
    gpio_put(PIN_INT, !comm_irq());   // active low
}

static void read_spi_fifo(void)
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

static void spi_irq_handler(void)
{
    read_spi_fifo();
    update_pins();
}

// Bytes still in the RX FIFO came before the pulse: queue them first, so the
// resync drops them too.
static void resync_irq_handler(uint gpio, uint32_t events)
{
    (void)gpio;
    (void)events;
    read_spi_fifo();
    comm_resync();
    update_pins();
}

static void output_pin(uint pin, bool level)
{
    gpio_init(pin);
    gpio_put(pin, level);
    gpio_set_dir(pin, GPIO_OUT);
}

static void pins_start(void)
{
    output_pin(PIN_BUSY, true);   // busy until the first comm_poll
    output_pin(PIN_INT, true);    // no events
    gpio_init(PIN_RESYNC);
    gpio_set_dir(PIN_RESYNC, GPIO_IN);
    gpio_pull_up(PIN_RESYNC);     // unconnected = never fires
    gpio_set_irq_enabled_with_callback(PIN_RESYNC, GPIO_IRQ_EDGE_FALL, true, resync_irq_handler);
    printf("comm: GP13 busy (high), GP6 interrupt (low), GP12 resync (falling edge)\n");
}

static void uart_irq_handler(void)
{
    while (uart_is_readable(COMM_UART)) {
        uint8_t byte = (uint8_t)uart_getc(COMM_UART);
        comm_uart_received(&byte, 1);
    }
}

void comm_uart_write(const uint8_t *data, size_t n)
{
    uart_write_blocking(COMM_UART, data, n);
}

bool comm_uart_set_baud(uint32_t baud)
{
    uart_tx_wait_blocking(COMM_UART);
    uint actual = uart_set_baudrate(COMM_UART, baud);
    printf("comm: UART0 %lu baud (actual %u)\n", (unsigned long)baud, actual);
    return true;
}

static void uart_start(void)
{
    uart_init(COMM_UART, UART_BAUD);
    uart_set_format(COMM_UART, 8, 1, UART_PARITY_NONE);
    uart_set_hw_flow(COMM_UART, false, false);
    uart_set_fifo_enabled(COMM_UART, true);
    gpio_set_function(UART_TX_PIN, UART_FUNCSEL_NUM(COMM_UART, UART_TX_PIN));
    gpio_set_function(UART_RX_PIN, UART_FUNCSEL_NUM(COMM_UART, UART_RX_PIN));
    irq_set_exclusive_handler(UART0_IRQ, uart_irq_handler);
    irq_set_enabled(UART0_IRQ, true);
    uart_set_irqs_enabled(COMM_UART, true, false);   // RX (FIFO level or timeout)
    printf("comm: UART0 %d baud 8N1, GP0 TX, GP1 RX\n", UART_BAUD);
}

bool comm_init(Framebuffer *fb)
{
    critical_section_init(&lock);
    pins_start();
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
    uart_start();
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
    uint32_t saved = save_and_disable_interrupts();   // not comm_lock: comm_irq takes it
    update_pins();
    restore_interrupts(saved);
    report_overruns(&tx_overruns, "TX FIFO full, event bytes lost");
    report_overruns(&rx_overruns, "RX FIFO overflowed, host bytes lost");
}

void comm_stop(void)
{
    gpio_set_irq_enabled(PIN_RESYNC, GPIO_IRQ_EDGE_FALL, false);
    irq_set_enabled(SPI0_IRQ, false);
    irq_set_enabled(UART0_IRQ, false);
    uart_deinit(COMM_UART);
    spi_deinit(COMM_SPI);
}
