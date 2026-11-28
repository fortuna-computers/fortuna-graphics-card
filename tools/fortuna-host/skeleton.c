// nanosleep is outside strict C23.
#define _DEFAULT_SOURCE

#include "skeleton.h"

#include "animation.h"
#include "fortuna_client.h"
#include "picture.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

enum {
    READ_CHUNK = 32,
    READ_ATTEMPTS = 100,   // with a 1 ms pause between them: about 100 ms
};

static void print_bytes(const char *label, const uint8_t *bytes, size_t n)
{
    printf("%s", label);
    for (size_t i = 0; i < n; i++)
        printf(" %02X", bytes[i]);
    printf("\n");
}

static void pause_1ms(void)
{
    struct timespec t = { .tv_sec = 0, .tv_nsec = 1000000 };
    nanosleep(&t, nullptr);
}

// Sends cmd, then clocks idle bytes until an event of the wanted type
// arrives. Other events are printed and skipped. (No interrupt pin yet, so
// this polls.)
static bool command_and_wait(const Link *link, const uint8_t *cmd, size_t len,
                             FcEventType wanted, FcEvent *out)
{
    print_bytes("send:", cmd, len);
    FcParser parser;
    fc_parser_init(&parser);
    uint8_t rx[READ_CHUNK];
    uint8_t idle[READ_CHUNK];
    memset(idle, 0xFF, sizeof idle);

    // Events already queued on the card come back during cmd itself.
    const uint8_t *tx = cmd;
    size_t n = len;
    for (int attempt = 0; attempt < READ_ATTEMPTS; attempt++) {
        if (!link->transfer(tx, rx, n))
            return false;
        for (size_t i = 0; i < n; i++) {
            if (!fc_parser_feed(&parser, rx[i], out))
                continue;
            if (out->type == wanted)
                return true;
            if (out->type == FC_EV_ERROR)
                fprintf(stderr, "unexpected byte 0x%02X (stream out of sync?)\n", out->error_byte);
            else
                fprintf(stderr, "skipping event of type %d\n", out->type);
        }
        tx = idle;
        n = sizeof idle;
        pause_1ms();
    }
    fprintf(stderr, "no reply from the card (wiring, SPI mode or firmware?)\n");
    return false;
}

static const char *output_name(uint8_t type)
{
    switch (type) {
    case FC_OUTPUT_VGA:      return "VGA";
    case FC_OUTPUT_DVI:      return "DVI";
    case FC_OUTPUT_EMULATOR: return "emulator";
    default:                 return "unknown";
    }
}

static void print_resolutions(const char *label, uint8_t bits)
{
    printf("  %-20s", label);
    if (bits == 0)
        printf(" none");
    if (bits & FC_RES_640X480)
        printf(" 640x480");
    if (bits & FC_RES_640X240)
        printf(" 640x240");
    if (bits & FC_RES_320X240)
        printf(" 320x240");
    printf("\n");
}

static bool step_info(const Link *link)
{
    printf("\n== info (0x00)\n");
    uint8_t cmd[8];
    int len = fc_info(cmd, sizeof cmd);
    FcEvent ev;
    if (len < 0 || !command_and_wait(link, cmd, (size_t)len, FC_EV_INFO, &ev))
        return false;

    const FcInfo *i = &ev.info;
    printf("  protocol version     %u%s\n", i->protocol_version,
           i->protocol_version == FC_PROTOCOL_VERSION ? "" : " (this program speaks another version!)");
    printf("  mode / resolution    %u / %u\n", i->mode, i->resolution);
    printf("  total memory         %lu bytes\n", (unsigned long)i->total_memory);
    printf("  available memory     %lu bytes\n", (unsigned long)i->available_memory);
    printf("  largest free block   %lu bytes\n", (unsigned long)i->largest_free_block);
    print_resolutions("single buffer", i->resolutions_single);
    print_resolutions("double buffer", i->resolutions_double);
    printf("  keyboard / mouse     %s / %s\n", i->keyboard_connected ? "yes" : "no",
           i->mouse_connected ? "yes" : "no");
    printf("  output               %s\n", output_name(i->output_type));
    printf("  max SPI clock        %u MHz\n", i->max_spi_clock_mhz);
    return true;
}

// The test picture (picture.c): drawing commands have no reply, so the
// info query afterwards confirms the card got through them.
static bool step_picture(const Link *link)
{
    printf("\n== test picture (drawing commands 0x20-0x27)\n");
    uint8_t cmd[2048];
    uint8_t rx[sizeof cmd];
    int len = picture_build(cmd, sizeof cmd);
    if (len < 0) {
        fprintf(stderr, "test picture larger than %zu bytes\n", sizeof cmd);
        return false;
    }
    printf("send: %d bytes\n", len);
    if (!link->transfer(cmd, rx, (size_t)len))
        return false;
    for (int i = 0; i < len; i++) {
        if (rx[i] != 0xFF) {   // nothing should be queued on the card now
            fprintf(stderr, "unexpected event bytes from the card (first 0x%02X), ignored\n", rx[i]);
            break;
        }
    }
    return true;
}

static double now_seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void print_rate(const char *label, long frames, long bytes, double seconds)
{
    printf("  %-6s %6.1f frames/s  %7.1f KB/s  %6.2f ms/frame  (%ld frames, %ld bytes, %.1f s)\n",
           label, frames / seconds, bytes / seconds / 1024.0, seconds * 1000.0 / frames,
           frames, bytes, seconds);
}

// Bouncing shapes (animation.c), streamed as fast as the link takes them:
// no round trip per frame, so the numbers measure the link. If the card
// draws slower than that, its receive queue fills and the card logs the
// bytes it dropped (no busy pin yet).
static bool step_animation(const Link *link, int seconds)
{
    printf("\n== animation (%d s, filled circles and rectangles, no sync)\n", seconds);
    Animation anim;
    animation_init(&anim);
    uint8_t cmd[512];
    uint8_t rx[sizeof cmd];
    long frames = 0, bytes = 0, events = 0;
    long tick_frames = 0, tick_bytes = 0;
    double begin = now_seconds();
    double tick = begin;
    double now = begin;
    while (now - begin < seconds) {
        int len = animation_frame(&anim, cmd, sizeof cmd);
        if (len < 0) {
            fprintf(stderr, "animation frame larger than %zu bytes\n", sizeof cmd);
            return false;
        }
        if (!link->transfer(cmd, rx, (size_t)len))
            return false;
        for (int i = 0; i < len; i++)
            events += rx[i] != 0xFF;
        frames++;
        bytes += len;
        tick_frames++;
        tick_bytes += len;
        now = now_seconds();
        if (now - tick >= 1.0) {
            print_rate("", tick_frames, tick_bytes, now - tick);
            tick = now;
            tick_frames = tick_bytes = 0;
        }
    }
    print_rate("total", frames, bytes, now - begin);
    if (events > 0)
        fprintf(stderr, "  %ld unexpected event bytes from the card, ignored\n", events);
    return true;
}

bool skeleton_run(const Link *link, int animate_seconds)
{
    if (!step_picture(link) || !step_info(link))
        return false;
    return animate_seconds <= 0 || step_animation(link, animate_seconds);
}
