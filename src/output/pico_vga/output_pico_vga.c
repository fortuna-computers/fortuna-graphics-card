// Output for the Pico 2: 640x480@60 VGA on the fortuna-vga circuit, ported
// from fortuna-vga/firmware/vga (640x480 only; no pointer, FPS overlay or
// other modes yet).
//
// Three PIO state machines make the signal: hsync and vsync run forever, and
// rgb640 shifts out pixels while vsync says the line is active. Two chained
// DMA channels feed the pixels: channel 0 sends one framebuffer row to the
// RGB FIFO, then channel 1 reloads channel 0's read address from
// next_line_address and restarts it. The end-of-row interrupt sets
// next_line_address to the row after the one being sent.
//
// Core 1 owns the video: output_start launches it, and the DMA interrupt is
// installed there so drawing on core 0 never delays a line.
#include "output/output.h"

#include <hardware/clocks.h>
#include <hardware/dma.h>
#include <hardware/gpio.h>
#include <hardware/irq.h>
#include <hardware/pio.h>
#include <pico/multicore.h>
#include <pico/stdlib.h>
#include <stdio.h>

#include "hsync.pio.h"
#include "rgb640.pio.h"
#include "vsync.pio.h"

// GPIO pins. The color pins are consecutive, in color-index bit order (bit 0 = BLUE_PIN).
enum { HSYNC_PIN = 16, VSYNC_PIN, BLUE_PIN, LO_GREEN_PIN, HI_GREEN_PIN, RED_PIN };

enum { WIDTH = 640, HEIGHT = 480 };

// The PIO programs count cycles of a 150 MHz clock (RGB: 6 cycles per pixel) and of the 25 MHz
// pixel clock (sync). The dividers are derived from the real system clock.
#define RGB_CLOCK_HZ  150000000u
#define SYNC_CLOCK_HZ  25000000u

// Values loaded into the sync programs' counters.
#define H_ACTIVE 655    // active + front porch - 1, minus one cycle for the mov
#define V_ACTIVE 479    // active lines - 1

enum { HSYNC_SM = 0, VSYNC_SM = 1, RGB_SM = 2 };

static const Framebuffer *shown;
static int rgb_chan_0, rgb_chan_1;
static const void *next_line_address;   // read by DMA channel 1
static int current_line;                // row DMA channel 0 is sending
static volatile uint32_t frame_count;   // bumped as vertical blanking starts

static const void *line_address(int line)
{
    return shown->pixels + (size_t)line * (size_t)shown->stride;
}

// Channel 0 has finished a row. Channel 1 has already restarted it on the next row (chained, so
// within a few cycles), so next_line_address must now point to the row after that one.
static void __not_in_flash_func(dma_handler)(void)
{
    if (!(dma_hw->ints0 & (1u << rgb_chan_0)))     // DMA_IRQ_0 is shared
        return;
    dma_hw->ints0 = 1u << rgb_chan_0;

    current_line++;
    if (current_line >= HEIGHT) {
        current_line = 0;
        frame_count++;
    }
    int next_line = current_line + 1 < HEIGHT ? current_line + 1 : 0;
    next_line_address = line_address(next_line);
}

static void start_dma(void)
{
    rgb_chan_0 = dma_claim_unused_channel(true);
    rgb_chan_1 = dma_claim_unused_channel(true);

    dma_channel_config c0 = dma_channel_get_default_config(rgb_chan_0);
    channel_config_set_transfer_data_size(&c0, DMA_SIZE_8);
    channel_config_set_read_increment(&c0, true);
    channel_config_set_write_increment(&c0, false);
    channel_config_set_dreq(&c0, pio_get_dreq(pio0, RGB_SM, true));
    channel_config_set_chain_to(&c0, rgb_chan_1);
    dma_channel_configure(rgb_chan_0, &c0, &pio0->txf[RGB_SM], line_address(0), WIDTH / 2, false);

    dma_channel_config c1 = dma_channel_get_default_config(rgb_chan_1);
    channel_config_set_transfer_data_size(&c1, DMA_SIZE_32);
    channel_config_set_read_increment(&c1, false);
    channel_config_set_write_increment(&c1, false);
    channel_config_set_chain_to(&c1, rgb_chan_0);
    dma_channel_configure(rgb_chan_1, &c1, &dma_hw->ch[rgb_chan_0].read_addr, &next_line_address, 1, false);

    current_line = 0;
    next_line_address = line_address(1);

    // Shared, so other libraries can still use DMA_IRQ_0; ours runs first at top priority.
    irq_add_shared_handler(DMA_IRQ_0, dma_handler, PICO_SHARED_IRQ_HANDLER_HIGHEST_ORDER_PRIORITY);
    irq_set_priority(DMA_IRQ_0, 0);
    irq_set_enabled(DMA_IRQ_0, true);
    dma_hw->ints0 = 1u << rgb_chan_0;
    dma_channel_set_irq0_enabled(rgb_chan_0, true);

    dma_start_channel_mask(1u << rgb_chan_0);
}

static void start_vga(void)
{
    uint32_t sys_hz = clock_get_hz(clk_sys);
    float rgb_clkdiv = (float)sys_hz / RGB_CLOCK_HZ;
    float sync_clkdiv = (float)sys_hz / SYNC_CLOCK_HZ;

    uint hsync_offset = pio_add_program(pio0, &hsync_program);
    uint vsync_offset = pio_add_program(pio0, &vsync_program);
    uint rgb_offset = pio_add_program(pio0, &rgb640_program);
    hsync_program_init(pio0, HSYNC_SM, hsync_offset, HSYNC_PIN, sync_clkdiv);
    vsync_program_init(pio0, VSYNC_SM, vsync_offset, VSYNC_PIN, sync_clkdiv);
    rgb640_program_init(pio0, RGB_SM, rgb_offset, BLUE_PIN, rgb_clkdiv);

    pio_sm_put_blocking(pio0, HSYNC_SM, H_ACTIVE);
    pio_sm_put_blocking(pio0, VSYNC_SM, V_ACTIVE);
    pio_sm_put_blocking(pio0, RGB_SM, WIDTH / 2 - 1);     // pixel pairs per line, minus one

    start_dma();

    // All three start on the same cycle, so the RGB program's first line is screen line 0.
    pio_enable_sm_mask_in_sync(pio0, (1u << HSYNC_SM) | (1u << VSYNC_SM) | (1u << RGB_SM));
}

static void core1_entry(void)
{
    start_vga();
    multicore_fifo_push_blocking(0);    // tell core 0 the video is running
    for (;;)
        __wfi();                        // everything happens in dma_handler
}

bool output_start(const Framebuffer *fb)
{
    if (fb->width != WIDTH || fb->height != HEIGHT || fb->stride != WIDTH / 2) {
        fprintf(stderr, "output: VGA needs a %dx%d framebuffer, got %dx%d (stride %d)\n",
               WIDTH, HEIGHT, fb->width, fb->height, fb->stride);
        return false;
    }
    uint32_t sys_hz = clock_get_hz(clk_sys);
    if (sys_hz < RGB_CLOCK_HZ) {
        fprintf(stderr, "output: system clock %lu Hz is below the %lu Hz VGA needs\n",
               (unsigned long)sys_hz, (unsigned long)RGB_CLOCK_HZ);
        return false;
    }

    shown = fb;
    multicore_launch_core1(core1_entry);
    multicore_fifo_pop_blocking();
    printf("output: VGA 640x480@60 running on core 1\n");
    return true;
}

// The frame is already on screen (the DMA reads the framebuffer directly); just wait for the
// start of the next vertical blanking.
bool output_frame(void)
{
    uint32_t frame = frame_count;
    while (frame_count == frame)
        tight_loop_contents();
    return true;
}

// The two channels restart each other, so waiting for them never ends: first make each chain to
// itself (which does not chain), then abort both.
static void stop_dma(void)
{
    dma_channel_set_irq0_enabled(rgb_chan_0, false);
    hw_write_masked(&dma_hw->ch[rgb_chan_0].al1_ctrl, (uint)rgb_chan_0 << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB,
                    DMA_CH0_CTRL_TRIG_CHAIN_TO_BITS);
    hw_write_masked(&dma_hw->ch[rgb_chan_1].al1_ctrl, (uint)rgb_chan_1 << DMA_CH0_CTRL_TRIG_CHAIN_TO_LSB,
                    DMA_CH0_CTRL_TRIG_CHAIN_TO_BITS);
    uint32_t mask = (1u << rgb_chan_0) | (1u << rgb_chan_1);
    dma_hw->abort = mask;
    while (dma_hw->abort & mask)
        tight_loop_contents();
    dma_hw->ints0 = 1u << rgb_chan_0;
}

void output_stop(void)
{
    if (shown == nullptr)
        return;
    stop_dma();
    pio_set_sm_mask_enabled(pio0, (1u << HSYNC_SM) | (1u << VSYNC_SM) | (1u << RGB_SM), false);
    multicore_reset_core1();
    shown = nullptr;
}
