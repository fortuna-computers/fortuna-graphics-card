#include "comm_core.h"

#include "commands.h"
#include "demo/demo.h"
#include "dispatch.h"
#include "events.h"
#include "fonts/fonts.h"
#include "framebuffer/slot_memory.h"
#include "images/images.h"
#include "input/input_core.h"
#include "input_events.h"
#include "memmap/memmap.h"
#include "rx_queue.h"
#include "terminal/terminal.h"
#include "terminal_mode.h"
#include "uart_queue.h"

#include <stdio.h>

// Whether the bytes ignored while the demo runs were reported.
static bool demo_ignore_logged;
// Whether UART bytes ignored outside terminal mode were reported (once per
// stay in graphics mode).
static bool uart_ignore_logged;
static Framebuffer *card_fb;

bool comm_core_init(Framebuffer *fb)
{
    if (fb == nullptr) {
        fprintf(stderr, "comm: no framebuffer to draw into\n");
        return false;
    }
    terminal_mode_leave();
    memmap_reset();
    card_fb = fb;
    rxq_reset();
    uartq_reset();
    uart_ignore_logged = false;
    events_reset();
    input_events_reset();
    dispatch_reset(fb);
    commands_reset();
    demo_ignore_logged = false;
    images_delete_all();   // a card starts with empty slots
    fonts_delete_all();
    slot_memory_release();
    slot_memory_claim();   // logs if the heap is full; the card still draws
    return true;
}

uint8_t comm_spi_exchange(uint8_t mosi)
{
    rxq_push(mosi);
    return event_stream_next();
}

void comm_resync(void)
{
    rxq_resync();
}

void comm_uart_received(const uint8_t *data, size_t n)
{
    for (size_t i = 0; i < n; i++)
        uartq_push(data[i]);
}

bool comm_start_terminal(void)
{
    return terminal_mode_enter(card_fb);
}

bool comm_busy(void)
{
    return rxq_busy() || commands_defragment_waiting();
}

bool comm_irq(void)
{
    return events_pending();
}

// While the demo runs (0xF0, until reset) it owns the card: host bytes are
// dropped unread and the keyboard and mouse go to the demo, not the host.
static void drop_host_bytes(void)
{
    size_t n = rxq_count();
    if (n > 0) {
        rxq_drop(n);
        if (!demo_ignore_logged)
            fprintf(stderr, "comm: demo running, host bytes ignored until reset\n");
        demo_ignore_logged = true;
    }
}

static void run_demo(void)
{
    drop_host_bytes();
    demo_step();
}

// Outside terminal mode nobody reads the UART.
static void drop_uart_bytes(void)
{
    uint8_t chunk[256];
    size_t n = uartq_take(chunk, sizeof chunk);
    if (n == 0)
        return;
    while (uartq_take(chunk, sizeof chunk) > 0) {
    }
    if (!uart_ignore_logged)
        fprintf(stderr, "comm: UART bytes ignored outside terminal mode\n");
    uart_ignore_logged = true;
}

// Terminal mode: the UART and the keyboard go to the terminal; SPI commands
// still run, but only those marked .terminal in commands.c (info, mode
// switch, demo, echo, no-op); the dispatcher skips the rest.
static void run_terminal(void)
{
    uint8_t chunk[256];
    size_t n;
    while ((n = uartq_take(chunk, sizeof chunk)) > 0)
        terminal_receive(chunk, n);
    InputEvent ev;
    while (input_next_event(&ev)) {
        if (memmap_is_key(&ev)) {
            memmap_open(card_fb);
            return;   // the card stands still while the map is open
        }
        terminal_input(&ev);
    }
    dispatch_run();
    if (terminal_mode_active())   // a mode switch may have just left it
        terminal_poll();
    else
        uart_ignore_logged = false;
}

// While the RAM map is open the card stands still: host commands and UART
// bytes wait in their queues (graphics mode and the demo still drop UART
// bytes, the demo host bytes too, as always), and input only goes to the
// map, whose key presses close it. The demo is paused.
static void run_memmap(void)
{
    InputEvent ev;
    while (memmap_is_open() && input_next_event(&ev))
        memmap_input(&ev);
    if (demo_running())
        drop_host_bytes();
    if (!terminal_mode_active())
        drop_uart_bytes();
}

void comm_core_run(void)
{
    dispatch_resync();
    if (memmap_is_open()) {
        run_memmap();
        if (memmap_is_open())
            return;
    }
    commands_run_defragment();   // busy has been up since the last run
    if (demo_running()) {
        drop_uart_bytes();
        run_demo();
    } else if (terminal_mode_active()) {
        run_terminal();
    } else {
        drop_uart_bytes();
        if (input_events_forward())
            memmap_open(card_fb);
        if (!memmap_is_open())
            dispatch_run();
    }

    uint32_t lost_bytes = rxq_take_dropped();
    if (lost_bytes > 0)
        fprintf(stderr, "comm: receive queue full, %lu bytes dropped (host ignored busy?)\n",
                (unsigned long)lost_bytes);
    uint32_t lost_uart = uartq_take_dropped();
    if (lost_uart > 0)
        fprintf(stderr, "comm: UART queue full, %lu bytes dropped\n", (unsigned long)lost_uart);
    uint32_t lost_input = input_take_dropped();
    if (lost_input > 0)
        fprintf(stderr, "comm: input queue full, %lu input events dropped\n",
                (unsigned long)lost_input);
    uint32_t lost_events = events_take_dropped();
    if (lost_events > 0)
        fprintf(stderr, "comm: event queue full, %lu oldest events dropped\n",
                (unsigned long)lost_events);
}
