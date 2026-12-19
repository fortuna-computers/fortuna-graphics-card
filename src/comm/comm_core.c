#include "comm_core.h"

#include "comm_local.h"
#include "commands.h"
#include "screenshot.h"
#include "demo/demo.h"
#include "dispatch.h"
#include "drag.h"
#include "events.h"
#include "frames.h"
#include "fonts/fonts.h"
#include "gui/windows.h"
#include "framebuffer/slot_memory.h"
#include "images/images.h"
#include "input/graphics_setup.h"
#include "input/input_core.h"
#include "input/layout.h"
#include "output/aspect.h"
#include "input_events.h"
#include "resize.h"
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
    gui_leave();
    terminal_mode_leave();
    card_fb = fb;
    resize_init(fb);
    rxq_reset();
    uartq_reset();
    uart_ignore_logged = false;
    events_reset();
    input_events_reset();
    dispatch_reset(fb);
    commands_reset();
    frames_reset();
    screenshot_reset();
    demo_ignore_logged = false;
    images_delete_all();   // a card starts with empty slots
    fonts_delete_all();
    slot_memory_release();
    slot_memory_claim();   // logs if the heap is full; the card still draws
    return true;
}

// While the demo runs its built-in host reads the events (comm_local.h).
// The flag only ever turns on, between two exchanges.
uint8_t comm_spi_exchange(uint8_t mosi)
{
    rxq_push(mosi);
    return demo_running() ? EVENT_IDLE : event_stream_next();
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

// comm_local.h lives here, not in a file of its own: the demo calls it from
// a library linked after the platform's archive, which would leave a file
// nothing else uses out of the link.
void comm_local_send(const uint8_t *bytes, size_t n)
{
    dispatch_run_local(bytes, n);
}

uint8_t comm_local_event_byte(void)
{
    return event_stream_next();
}

void comm_local_input(const InputEvent *ev)
{
    input_events_send(ev);
}

bool comm_local_dragging(void)
{
    return drag_moving() || resize_active();
}

bool comm_busy(void)
{
    return rxq_busy() || commands_defragment_waiting();
}

bool comm_irq(void)
{
    return !demo_running() && events_pending();
}

// While the demo runs (0xF0, until reset) it owns the card: host bytes are
// dropped unread and the keyboard and mouse go to the demo, not the host.
static void run_demo(void)
{
    size_t n = rxq_count();
    if (n > 0) {
        rxq_drop(n);
        if (!demo_ignore_logged)
            fprintf(stderr, "comm: demo running, host bytes ignored until reset\n");
        demo_ignore_logged = true;
    }
    // A drag moves the window only in a pass where the demo draws its next
    // frame (no swap pending), so its WM repaints what the move uncovered
    // at once. While the move waits for the video to pass its rows
    // (drag.c), the demo's frame waits with it.
    if (!fb_swap_pending(card_fb)) {
        if (!drag_ready())
            return;
        drag_step();
    }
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
    while (input_next_event(&ev))
        terminal_input(&ev);
    dispatch_run();
    if (terminal_mode_active())   // a mode switch may have just left it
        terminal_poll();
    else
        uart_ignore_logged = false;
}

// ---- graphics mode's setup menu (input/graphics_setup.h) ---------------------

// What the menu starts from: the saved choice, unless the host set another
// aspect ratio (0x02), as the terminal's menu does.
static GraphicsSetupChoice setup_choice_now(const TerminalSettings *s)
{
    GraphicsSetupAspect aspect = s->aspect_auto ? GRAPHICS_SETUP_AUTO
                               : s->aspect == OUTPUT_ASPECT_16_9 ? GRAPHICS_SETUP_16_9
                                                                 : GRAPHICS_SETUP_4_3;
    if (output_aspect() != s->aspect)
        aspect = output_aspect() == OUTPUT_ASPECT_16_9 ? GRAPHICS_SETUP_16_9 : GRAPHICS_SETUP_4_3;
    return (GraphicsSetupChoice){ .aspect = aspect, .layout = s->layout };
}

// The menu closed: the output takes the aspect ratio (graphics and GUI mode:
// maybe a 4:3 resolution and an event for the host), the terminal's settings
// take both, and they are saved. Waits while a host list or stream command
// is halfway through or a swap is pending, which a mode switch would cut.
static void apply_setup_menu(void)
{
    static bool waiting;
    static GraphicsSetupChoice choice;
    if (!waiting)
        waiting = graphics_setup_take_result(&choice);
    if (!waiting)
        return;
    if (demo_running()) {
        fprintf(stderr, "comm: setup menu closed while the demo runs, choice dropped\n");
        waiting = false;
        return;
    }
    if (dispatch_mid_command() || fb_swap_pending(card_fb))
        return;
    waiting = false;

    TerminalSettings s = *terminal_settings();
    s.layout = choice.layout < LAYOUT_COUNT ? choice.layout : 0;
    s.aspect_auto = choice.aspect == GRAPHICS_SETUP_AUTO;
    s.aspect = choice.aspect == GRAPHICS_SETUP_AUTO   ? terminal_auto_aspect()
             : choice.aspect == GRAPHICS_SETUP_16_9 ? OUTPUT_ASPECT_16_9
                                                    : OUTPUT_ASPECT_4_3;
    if (s.aspect == OUTPUT_ASPECT_4_3)
        s.resolution = output_narrow_resolution(s.resolution);   // the terminal's, as its menu does
    if (!terminal_mode_active())
        commands_menu_aspect(card_fb, s.aspect);
    terminal_save_settings(&s);
}

static void graphics_setup_pass(void)
{
    const TerminalSettings *s = terminal_settings();
    graphics_setup_publish(!demo_running() && !terminal_mode_active(), setup_choice_now(s),
                           terminal_auto_aspect());
    apply_setup_menu();
}

void comm_core_run(void)
{
    dispatch_resync();
    commands_run_defragment();   // busy has been up since the last run
    if (demo_running()) {
        drop_uart_bytes();
        run_demo();
    } else if (terminal_mode_active()) {
        run_terminal();
    } else {
        drop_uart_bytes();
        input_events_forward();
        drag_step();
        dispatch_run();
    }
    resize_step();   // in every mode: a mode switch ends a resize
    graphics_setup_pass();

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
