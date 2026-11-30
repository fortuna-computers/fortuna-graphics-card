// Output for the Pico 2: VGA on the fortuna-vga circuit, ported from
// fortuna-vga/firmware/vga. The signal is
// always 640x480@60; 640x240 sends each framebuffer row twice, and 320x240
// also doubles each pixel (the rgb320 program holds it twice as long).
//
// Three PIO state machines make the signal: hsync and vsync run forever, and
// the RGB program (rgb640 or rgb320) shifts out pixels while vsync says the
// line is active. Two chained DMA channels feed the pixels: channel 0 sends
// one framebuffer row to the RGB FIFO, then channel 1 reloads channel 0's
// read address from next_line_address and restarts it. The end-of-line
// interrupt sets next_line_address to the line after the one being sent.
//
// The interrupt counts lines; nothing in the hardware tells it which line is
// on screen. If it misses lines (core 1 paused with interrupts off while
// core 0 writes flash, e.g. saving the settings), the count falls behind the
// screen and the picture shows shifted down. So at each frame's end it checks
// that vsync really is in blanking, and if not core 1 restarts the pixel
// output in step with vsync (output_frame).
//
// Mouse pointer: for each screen line the pointer crosses, the interrupt
// copies the framebuffer row into one of two line buffers (one is being sent
// while the other is prepared), draws the pointer on the copy and sends that
// instead. So the pointer always sits on the live framebuffer, with nothing
// to go stale. Its position is taken once per frame, so it never tears.
//
// Core 1 owns the video: output_start runs there (platforms/pico2/main.c),
// so the DMA interrupt is installed there and drawing on core 0 never delays
// a line; mode switches run there between frames (output_frame). The bell
// (GP11, active high) is driven from core 0's timer.
#include "output/output.h"

#include "framebuffer/corner_dots.h"
#include "framebuffer/box_overlay.h"
#include "framebuffer/fps.h"
#include "framebuffer/pointer.h"

#include <hardware/clocks.h>
#include <hardware/dma.h>
#include <hardware/gpio.h>
#include <hardware/irq.h>
#include <hardware/pio.h>
#include <hardware/sync.h>
#include <pico/stdlib.h>
#include <stdio.h>

#include "hsync.pio.h"
#include "rgb320.pio.h"
#include "rgb640.pio.h"
#include "vsync.pio.h"

// GPIO pins. The color pins are consecutive, in color-index bit order (bit 0 = BLUE_PIN).
enum { HSYNC_PIN = 16, VSYNC_PIN, BLUE_PIN, LO_GREEN_PIN, HI_GREEN_PIN, RED_PIN };

enum { BELL_PIN = 11, BELL_MS = 100 };

enum { SCREEN_LINES = 480 };

// The PIO programs count cycles of a 150 MHz clock (RGB: 6 cycles per pixel) and of the 25 MHz
// pixel clock (sync). The dividers are derived from the real system clock.
#define RGB_CLOCK_HZ  150000000u
#define SYNC_CLOCK_HZ  25000000u

// Values loaded into the sync programs' counters.
#define H_ACTIVE 655    // active + front porch - 1, minus one cycle for the mov
#define V_ACTIVE 479    // active lines - 1

enum { HSYNC_SM = 0, VSYNC_SM = 1, RGB_SM = 2 };

static Framebuffer *fb;
static float rgb_clkdiv;
static const pio_program_t *rgb_program;   // loaded in PIO0 (it holds one RGB program at a time)
static uint rgb_offset;
static uint vsync_offset;
static int rgb_chan_0, rgb_chan_1;
static const void *next_line_address;   // read by DMA channel 1
static int current_line;                // screen line DMA channel 0 is sending
static const uint8_t *frame_pixels;     // buffer the frame being sent comes from
static bool flip_at_vsync;              // the frame being sent comes from the other buffer
static volatile uint32_t vsyncs;        // bumped as vertical blanking starts
static volatile bool out_of_step;       // the line count no longer matches the screen
static FbPointerFrame frame_pointer;    // the pointer as the frame being sent shows it
static uint32_t line_buffers[2][FB_MAX_STRIDE / 4];   // rows with the pointer drawn on
static int line_buffer;                 // the one prepared last

// Mode switch handed from core 0 to core 1.
static volatile bool mode_pending;
static FbResolution mode_resolution;
static bool mode_double;
static bool mode_ok;

static bool in_vblank(void);

// The row for a screen line, or a copy of it with the box overlay, the FPS overlay, the pointer and the corner dots drawn on (about
// 2 us of work in the interrupt). Rows are 160 or 320 bytes from a calloc'd buffer, so they copy as whole words.
static const void *__not_in_flash_func(line_address)(const uint8_t *pixels, int line)
{
    int row = fb->height == SCREEN_LINES ? line : line / 2;
    const uint8_t *src = pixels + (size_t)row * (size_t)fb->stride;
    if (!fb_pointer_on_row(frame_pointer, row) && !fb_fps_on_row(fb, row) && !fb_corner_dots_on_row(fb, row)
        && !fb_box_on_row(fb, row))
        return src;
    line_buffer ^= 1;
    uint32_t *dst = line_buffers[line_buffer];
    const uint32_t *src32 = (const uint32_t *)src;
    for (int i = fb->stride / 4 - 1; i >= 0; i--)
        dst[i] = src32[i];
    fb_box_overlay_row(fb, row, (uint8_t *)dst);
    fb_fps_overlay_row(fb, row, (uint8_t *)dst);
    fb_pointer_overlay_row(fb, frame_pointer, row, (uint8_t *)dst);
    fb_corner_dots_overlay_row(fb, row, (uint8_t *)dst);
    return dst;
}

// Channel 0 has finished a line. Channel 1 has already restarted it on the next line (chained, so
// within a few cycles), so next_line_address must now point to the line after that one.
//
// Buffer swap: the buffer of the next frame is chosen when line 0's address is set, as the last
// line starts. A swap requested by then is latched and done (fb_vsync) when the last line ends,
// so core 0 never draws into a buffer still being sent, and a later request waits a frame.
static void __not_in_flash_func(dma_handler)(void)
{
    if (!(dma_hw->ints0 & (1u << rgb_chan_0)))     // DMA_IRQ_0 is shared
        return;
    dma_hw->ints0 = 1u << rgb_chan_0;

    current_line++;
    if (current_line >= SCREEN_LINES) {
        current_line = 0;
        if (!in_vblank())   // the last line ended but the screen is elsewhere: lines were missed
            out_of_step = true;
        if (flip_at_vsync)
            fb_vsync(fb);
        vsyncs++;
    }
    int next_line = current_line + 1;
    if (next_line == SCREEN_LINES) {
        next_line = 0;
        flip_at_vsync = fb_swap_pending(fb);
        // With double buffering the drawn buffer becomes the shown one; with a single buffer
        // `pixels` is the shown buffer anyway.
        frame_pixels = flip_at_vsync ? fb->pixels : fb_shown(fb);
        frame_pointer = fb_pointer_frame(fb);
    }
    next_line_address = line_address(frame_pixels, next_line);
    if (current_line == 0)
        fb_fps_vsync(fb);   // after the address: the next line must not wait for it
}

static void start_dma(void)
{
    dma_channel_config c0 = dma_channel_get_default_config(rgb_chan_0);
    channel_config_set_transfer_data_size(&c0, DMA_SIZE_8);
    channel_config_set_read_increment(&c0, true);
    channel_config_set_write_increment(&c0, false);
    channel_config_set_dreq(&c0, pio_get_dreq(pio0, RGB_SM, true));
    channel_config_set_chain_to(&c0, rgb_chan_1);
    frame_pixels = fb_shown(fb);
    frame_pointer = fb_pointer_frame(fb);
    flip_at_vsync = false;
    dma_channel_configure(rgb_chan_0, &c0, &pio0->txf[RGB_SM], line_address(frame_pixels, 0),
                          (uint)fb->stride, false);

    dma_channel_config c1 = dma_channel_get_default_config(rgb_chan_1);
    channel_config_set_transfer_data_size(&c1, DMA_SIZE_32);
    channel_config_set_read_increment(&c1, false);
    channel_config_set_write_increment(&c1, false);
    channel_config_set_chain_to(&c1, rgb_chan_0);
    dma_channel_configure(rgb_chan_1, &c1, &dma_hw->ch[rgb_chan_0].read_addr, &next_line_address, 1, false);

    current_line = 0;
    out_of_step = false;
    next_line_address = line_address(frame_pixels, 1);

    dma_hw->ints0 = 1u << rgb_chan_0;
    dma_channel_set_irq0_enabled(rgb_chan_0, true);
    dma_start_channel_mask(1u << rgb_chan_0);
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

// True while the vsync state machine is in the front porch, sync pulse or back porch.
static bool __not_in_flash_func(in_vblank)(void)
{
    uint pc = pio_sm_get_pc(pio0, VSYNC_SM);
    return pc >= vsync_offset + vsync_offset_blanking && pc <= vsync_offset + vsync_wrap;
}

static void wait_for_vblank(void)
{
    while (in_vblank())     // if already blanking, wait for the next one (we want the whole of it)
        tight_loop_contents();
    while (!in_vblank())
        tight_loop_contents();
}

// Loads the RGB program for the framebuffer's width (PIO0 has room for one) and starts the pixel
// output during vertical blanking, so its first line is screen line 0. hsync and vsync keep
// running all along, so the monitor keeps its lock.
static void start_pixels(void)
{
    const pio_program_t *program = fb->width == 320 ? &rgb320_program : &rgb640_program;
    if (program != rgb_program) {
        if (rgb_program != nullptr)
            pio_remove_program(pio0, rgb_program, rgb_offset);
        rgb_offset = pio_add_program(pio0, program);
        rgb_program = program;
    }
    // pio_sm_init (inside *_program_init) clears the FIFOs and restarts the state machine.
    if (program == &rgb320_program)
        rgb320_program_init(pio0, RGB_SM, rgb_offset, BLUE_PIN, rgb_clkdiv);
    else
        rgb640_program_init(pio0, RGB_SM, rgb_offset, BLUE_PIN, rgb_clkdiv);
    pio_sm_put_blocking(pio0, RGB_SM, (uint32_t)fb->stride - 1);   // pixel pairs per line, minus one
    start_dma();

    // Interrupts off between the check and the start, so the blanking can't be missed.
    for (;;) {
        wait_for_vblank();
        uint32_t irq_state = save_and_disable_interrupts();
        bool ok = in_vblank();
        if (ok) {
            pio_interrupt_clear(pio0, 1);    // stale "active line" flags from while RGB was stopped
            pio_sm_set_enabled(pio0, RGB_SM, true);
        }
        restore_interrupts(irq_state);
        if (ok)
            return;
    }
}

static void stop_pixels(void)
{
    wait_for_vblank();
    stop_dma();
    pio_sm_set_enabled(pio0, RGB_SM, false);
    pio_sm_exec(pio0, RGB_SM, pio_encode_set(pio_pins, 0));    // black until restarted
}

static void start_vga(void)
{
    uint32_t sys_hz = clock_get_hz(clk_sys);
    rgb_clkdiv = (float)sys_hz / RGB_CLOCK_HZ;
    float sync_clkdiv = (float)sys_hz / SYNC_CLOCK_HZ;

    uint hsync_offset = pio_add_program(pio0, &hsync_program);
    vsync_offset = pio_add_program(pio0, &vsync_program);
    hsync_program_init(pio0, HSYNC_SM, hsync_offset, HSYNC_PIN, sync_clkdiv);
    vsync_program_init(pio0, VSYNC_SM, vsync_offset, VSYNC_PIN, sync_clkdiv);
    pio_sm_put_blocking(pio0, HSYNC_SM, H_ACTIVE);
    pio_sm_put_blocking(pio0, VSYNC_SM, V_ACTIVE);
    pio_enable_sm_mask_in_sync(pio0, (1u << HSYNC_SM) | (1u << VSYNC_SM));

    rgb_chan_0 = dma_claim_unused_channel(true);
    rgb_chan_1 = dma_claim_unused_channel(true);
    // Shared, so other libraries can still use DMA_IRQ_0; ours runs first at top priority.
    irq_add_shared_handler(DMA_IRQ_0, dma_handler, PICO_SHARED_IRQ_HANDLER_HIGHEST_ORDER_PRIORITY);
    irq_set_priority(DMA_IRQ_0, 0);
    irq_set_enabled(DMA_IRQ_0, true);

    start_pixels();
}

// On core 1, between frames: nothing reads the framebuffer while it is reallocated.
static void switch_mode(void)
{
    stop_pixels();
    mode_ok = fb_set_mode(fb, mode_resolution, mode_double);
    if (fb->buffers[0] != nullptr)   // on failure the old mode is back, or nothing fits (logged)
        start_pixels();
    __dmb();          // framebuffer changes visible before core 0 resumes
    mode_pending = false;
}

// The line count fell behind the screen (see the top of the file): restart the
// pixels at the next vertical blanking, which starts the count at line 0 again.
static void resync(void)
{
    stop_pixels();
    start_pixels();
    printf("output: video was out of step (lines missed), restarted\n");
}

// Bell: the buzzer circuit sounds while GP11 is high; it is driven low when
// quiet. An alarm on the default pool (core 0's timer interrupt) ends the
// beep.
static void start_bell(void)
{
    gpio_init(BELL_PIN);
    gpio_put(BELL_PIN, false);
    gpio_set_dir(BELL_PIN, GPIO_OUT);
}

static volatile alarm_id_t bell_alarm;   // 0 when quiet

static int64_t bell_off(alarm_id_t id, void *unused)
{
    (void)id;
    (void)unused;
    gpio_put(BELL_PIN, false);
    bell_alarm = 0;
    return 0;                         // don't repeat
}

void output_bell(void)
{
    if (bell_alarm > 0)
        cancel_alarm(bell_alarm);     // a beep in progress starts over
    gpio_put(BELL_PIN, true);         // sounding
    alarm_id_t alarm = add_alarm_in_ms(BELL_MS, bell_off, nullptr, true);
    if (alarm <= 0) {
        gpio_put(BELL_PIN, false);
        fprintf(stderr, "output: bell dropped, no free alarm\n");
        alarm = 0;
    }
    bell_alarm = alarm;
}

uint8_t output_resolutions(void)
{
    return (1u << FB_RES_COUNT) - 1;   // all of them; the signal is always 640x480@60
}

bool output_start(Framebuffer *new_fb)
{
    if (new_fb->resolution == FB_RES_CUSTOM) {
        fprintf(stderr, "output: VGA needs a framebuffer set up with fb_set_mode, got %dx%d\n",
                new_fb->width, new_fb->height);
        return false;
    }
    uint32_t sys_hz = clock_get_hz(clk_sys);
    if (sys_hz < RGB_CLOCK_HZ) {
        fprintf(stderr, "output: system clock %lu Hz is below the %lu Hz VGA needs\n",
                (unsigned long)sys_hz, (unsigned long)RGB_CLOCK_HZ);
        return false;
    }

    fb = new_fb;
    start_bell();
    start_vga();
    printf("output: VGA %dx%d running on core %u\n", fb->width, fb->height, get_core_num());
    return true;
}

bool output_set_mode(FbResolution resolution, bool double_buffer)
{
    mode_resolution = resolution;
    mode_double = double_buffer;
    __dmb();
    mode_pending = true;
    while (mode_pending)
        tight_loop_contents();
    __dmb();
    return mode_ok;
}

uint32_t output_vsync_count(void)
{
    return vsyncs;
}

// One pass of core 1's loop: the frame is already on screen (the DMA reads the framebuffer
// directly), so just sleep until the next interrupt (about once per line) and carry out a mode
// switch core 0 asked for. Returns quickly, so the loop can serve input as well.
bool output_frame(void)
{
    __wfi();
    if (mode_pending)
        switch_mode();
    if (out_of_step)
        resync();
    return true;
}

void output_stop(void)
{
    if (fb == nullptr)
        return;
    stop_dma();
    pio_set_sm_mask_enabled(pio0, (1u << HSYNC_SM) | (1u << VSYNC_SM) | (1u << RGB_SM), false);
    if (bell_alarm > 0)
        cancel_alarm(bell_alarm);
    gpio_put(BELL_PIN, false);
    bell_alarm = 0;
    fb = nullptr;
}
