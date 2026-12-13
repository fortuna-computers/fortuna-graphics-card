// Frame-budget benchmark (make BENCH=1): times the card's own drawing on the
// Pico, through the real command dispatcher (comm_local_send, as the demo's
// built-in host does), so the figures include parsing but not the SPI link.
// Prints them over RTT (make log) every few seconds, forever; the card does
// nothing else in this build. The figures go into doc/performance.md.
#include "bench.h"

#include "comm/comm_local.h"
#include "fortuna_client.h"
#include "gui/windows.h"
#include "images/fvb.h"

#include <hardware/clocks.h>
#include <pico/stdlib.h>
#include <stdio.h>

enum { SHEET = 64, SPRITE = 16, SLOT = 1, GAME = 1, MAX_SPRITES = 200 };

static uint8_t cmd[MAX_SPRITES * 16];

static void send(int len)
{
    if (len > 0)
        comm_local_send(cmd, (size_t)len);
    else
        printf("bench: a command didn't fit its buffer\n");
}

static void switch_mode(FcMode mode, FcResolution resolution)
{
    send(fc_mode_switch(cmd, sizeof cmd, mode, resolution));
}

// Microseconds per run of the commands in cmd[0..len), over `runs` runs.
static double time_commands(int len, int runs)
{
    uint64_t start = time_us_64();
    for (int i = 0; i < runs; i++)
        comm_local_send(cmd, (size_t)len);
    return (double)(time_us_64() - start) / runs;
}

// A 64x64 sheet of sixteen 16x16 sprites: a disc of radius 7 (about 60% of
// the cell) in a color of its own, color 0 transparent around it.
static void upload_sheet(void)
{
    static uint8_t pixels[SHEET * SHEET];
    for (int y = 0; y < SHEET; y++)
        for (int x = 0; x < SHEET; x++) {
            int cx = x % SPRITE - 7, cy = y % SPRITE - 7;
            int cell = (y / SPRITE) * 4 + x / SPRITE;
            pixels[y * SHEET + x] = cx * cx + cy * cy <= 49 ? (uint8_t)(1 + cell % 15) : 0;
        }
    static uint8_t fvb[FVB_HEADER_SIZE + SHEET * SHEET / 2];
    fvb_header h = { .version = FVB_VERSION, .width = SHEET, .height = SHEET, .transparent = 0,
                     .format = FVB_RAW };
    fvb_write_header(&h, fvb);
    fvb_pack_raw(pixels, SHEET, SHEET, fvb + FVB_HEADER_SIZE);
    send(fc_upload_image(cmd, sizeof cmd, SLOT, fvb, (uint32_t)sizeof fvb));
}

// n sprites (0x2A with a 16x16 sub-region, bit 4) at scattered positions,
// odd and even x alike, all on a 320x240 screen.
static int sprites(int n)
{
    int len = 0;
    uint32_t seed = 12345;
    for (int i = 0; i < n; i++) {
        seed = seed * 1103515245u + 12345u;
        int x = (int)(seed >> 8) % (320 - SPRITE), y = (int)(seed >> 20) % (240 - SPRITE);
        FcImageOptions opt = { .region = true, .rx = (uint16_t)(i % 4 * SPRITE),
                               .ry = (uint16_t)(i / 4 % 4 * SPRITE), .rw = SPRITE,
                               .rh = SPRITE };
        int n_bytes = fc_image_advanced(cmd + len, sizeof cmd - (size_t)len, (int16_t)x,
                                        (int16_t)y, SLOT, &opt);
        if (n_bytes < 0)
            return -1;
        len += n_bytes;
    }
    return len;
}

static void graphics_figures(void)
{
    switch_mode(FC_MODE_DOUBLE, FC_RESOLUTION_320X240);
    int len = fc_clear(cmd, sizeof cmd, 1);
    printf("bench: clear 320x240 (0x20):            %7.1f us\n", time_commands(len, 200));
    upload_sheet();
    static const int counts[] = { 50, 100, 200 };
    for (int i = 0; i < 3; i++) {
        len = sprites(counts[i]);
        double us = time_commands(len, 20);
        printf("bench: %3d sprites 16x16 (0x2A, bit 4): %7.1f us  (%.2f us each, %d bytes)\n",
               counts[i], us, us / counts[i], len);
    }
    len = fc_scroll(cmd, sizeof cmd, 0, 1, 0);
    printf("bench: scroll 320x240 up 1 (0x2E):      %7.1f us\n", time_commands(len, 100));
    len = fc_scroll(cmd, sizeof cmd, 2, 0, 0);
    printf("bench: scroll 320x240 left 2:           %7.1f us\n", time_commands(len, 100));
    len = fc_scroll(cmd, sizeof cmd, 1, 0, 0);
    printf("bench: scroll 320x240 left 1:           %7.1f us\n", time_commands(len, 100));
}

// Microseconds per swap of the game window (flip and copy to the screen;
// the wait for the VSync isn't counted).
static double time_swap(int runs)
{
    uint64_t start = time_us_64();
    for (int i = 0; i < runs; i++)
        gui_swap_window(GAME);
    return (double)(time_us_64() - start) / runs;
}

static void window_figures(void)
{
    switch_mode(FC_MODE_GUI, FC_RESOLUTION_640X480);
    FcWindow win = { .id = GAME, .x = 100, .y = 100, .w = 320, .h = 240, .background = 0 };
    send(fc_create_window(cmd, sizeof cmd, &win));
    send(fc_double_buffer(cmd, sizeof cmd, GAME, true));
    send(fc_set_target(cmd, sizeof cmd, GAME, FC_PART_CLIENT));
    int len = fc_clear(cmd, sizeof cmd, 1);
    printf("bench: clear a 320x240 back buffer:     %7.1f us\n", time_commands(len, 200));
    printf("bench: swap window 320x240, even x:     %7.1f us\n", time_swap(100));
    send(fc_configure_window(cmd, sizeof cmd, GAME, 101, 100, 320, 240));
    printf("bench: swap window 320x240, odd x:      %7.1f us\n", time_swap(100));
    len = fc_scroll(cmd, sizeof cmd, 0, 1, 0);
    printf("bench: scroll the back buffer up 1:     %7.1f us\n", time_commands(len, 100));
}

void bench_run(void)
{
    for (;;) {
        printf("bench: --- Pico 2, %lu MHz, times on core 0 while core 1 sends VGA ---\n",
               (unsigned long)(clock_get_hz(clk_sys) / 1000000));
        graphics_figures();
        window_figures();
        const unsigned spi_hz = 1200000;
        printf("bench: SPI at %u kHz: %u bytes per 60 Hz frame\n", spi_hz / 1000,
               spi_hz / 8 / 60);
        sleep_ms(3000);
    }
}
