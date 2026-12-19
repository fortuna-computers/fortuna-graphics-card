// nanosleep is outside strict C23.
#define _DEFAULT_SOURCE

#include "skeleton.h"

#include "animation.h"
#include "fortuna_client.h"
#include "gui_picture.h"
#include "picture.h"
#include "playground.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

enum {
    READ_CHUNK = 32,
    READ_ATTEMPTS = 100,   // with a 1 ms pause between them: about 100 ms
};

static const double MODE_SHOW_SECONDS = 2.0;
// Frame loops send one frame per VSync: the card holds everything after a
// swap until then, so a faster host would fill its queue. Over TCP the
// emulator reports each VSync; over SPI the Pi doesn't read the VSync pin
// yet, so the host ticks at 59 Hz, just under the VGA's 59.5 Hz.
static const double BUFFERED_FRAME_SECONDS = 1.0 / 59.0;

static void print_bytes(const char *label, const uint8_t *bytes, size_t n)
{
    printf("%s", label);
    for (size_t i = 0; i < n; i++)
        printf(" %02X", bytes[i]);
    printf("\n");
}

static void print_modifiers(uint8_t modifiers)
{
    static const char *const names[] = { "Shift", "Ctrl", "Alt", "Super" };
    for (int i = 0; i < 4; i++)
        if (modifiers & (1 << i))
            printf(" +%s", names[i]);
}

static const char *part_name(FcPart part)
{
    return part == FC_PART_CLIENT ? "client" : part == FC_PART_FRAME ? "frame" : "part ?";
}

static void print_input_event(const FcEvent *ev)
{
    static const char *const names[] = { "left", "right", "middle", "wheel up", "wheel down" };
    if (ev->type == FC_EV_KEYBOARD) {
        const FcKey *k = &ev->key;
        printf("  key 0x%02X %s", k->hid, ev->pressed ? "pressed" : "released");
        if (k->ch >= 0x20 && k->ch < 0x7F)
            printf(", char '%c'", (char)k->ch);
        else if (k->ch > 0x7F)
            printf(", char U+%04lX", (unsigned long)k->ch);
        else if (k->ch != 0)
            printf(", control char 0x%02lX", (unsigned long)k->ch);
        printf(", window %u", ev->window);
    } else if (ev->type == FC_EV_MOUSE_BUTTON) {
        const FcMouseButton *b = &ev->mouse_button;
        printf("  button %u (%s) %s at %d,%d in window %u %s%s", b->button,
               b->button < 5 ? names[b->button] : "?", ev->pressed ? "pressed" : "released", b->x,
               b->y, ev->window, part_name(ev->part), b->double_click ? " (double click)" : "");
    } else if (ev->type == FC_EV_MOUSE_MOTION) {
        const FcMouseMotion *m = &ev->mouse_motion;
        printf("  motion to %d,%d (moved %d,%d), buttons 0x%02X, in window %u %s", m->x, m->y,
               m->dx, m->dy, m->buttons, ev->window, part_name(ev->part));
    } else if (ev->type == FC_EV_EXPOSE) {
        const FcExpose *e = &ev->expose;
        printf("  expose window %u %s: %d,%d %ux%u, %u more\n", ev->window, part_name(ev->part),
               e->x, e->y, e->w, e->h, e->count);
        return;
    } else if (ev->type == FC_EV_CONFIGURED) {
        const FcConfigured *c = &ev->configured;
        printf("  configured window %u: %d,%d %ux%u (chosen by the card)\n", ev->window, c->x,
               c->y, c->w, c->h);
        return;
    } else if (ev->type == FC_EV_RESIZE_REQUESTED) {
        const FcResizeRequested *r = &ev->resize_requested;
        printf("  resize requested for window %u: %d,%d %ux%u\n", ev->window, r->x, r->y, r->w,
               r->h);
        return;
    } else if (ev->type == FC_EV_FRAME_BUTTON) {
        printf("  frame button %u %s in window %u", ev->frame_button.button,
               !ev->pressed                 ? (ev->frame_button.inside ? "released inside"
                                                                       : "released outside")
                                            : "pressed",
               ev->window);
    } else if (ev->type == FC_EV_FOCUS_CHANGED) {
        printf("  focus changed: window %u (was %u)\n", ev->window, ev->focus_changed.previous);
        return;
    } else if (ev->type == FC_EV_FRAME_SHOWN) {
        printf("  frame shown: window %u at VSync %u\n", ev->window, ev->frame_shown.vsync);
        return;
    } else if (ev->type == FC_EV_ASPECT_CHANGED) {
        printf("  aspect ratio changed in the setup menu: %s\n",
               ev->aspect == FC_ASPECT_16_9 ? "16:9" : "4:3");
        return;
    } else if (ev->type == FC_EV_ERROR) {
        printf("  unexpected byte 0x%02X (stream out of sync?)\n", ev->error_byte);
        return;
    } else {
        printf("  event of type %d\n", ev->type);
        return;
    }
    print_modifiers(ev->modifiers);
    printf("\n");
}

// Every byte the card sends back goes through this one parser, whichever
// step receives it: an event can arrive at any time (a key pressed while the
// picture is drawn) and be split across two transfers.
static FcParser stream;

// Feeds received bytes to the stream parser; events that complete here are
// not what the step waits for, so they are printed and skipped. Returns how
// many there were.
static long skip_events(const uint8_t *rx, size_t n)
{
    long events = 0;
    FcEvent ev;
    for (size_t i = 0; i < n; i++)
        if (fc_parser_feed(&stream, rx[i], &ev)) {
            printf("  skipping event:");
            print_input_event(&ev);
            events++;
        }
    return events;
}

static void pause_1ms(void)
{
    struct timespec t = { .tv_sec = 0, .tv_nsec = 1000000 };
    nanosleep(&t, nullptr);
}

// Sends cmd, then clocks idle bytes until an event of the wanted type
// arrives. Other events are printed and skipped; show prints the wanted
// one too, in its place among them. (No interrupt pin yet, so this polls.)
// Prints nothing for cmd itself (command_and_wait does).
static bool reply_to(const Link *link, const uint8_t *cmd, size_t len, FcEventType wanted,
                     FcEvent *out, bool show)
{
    uint8_t rx[READ_CHUNK];
    uint8_t idle[READ_CHUNK];
    memset(idle, 0xFF, sizeof idle);

    // Events already queued on the card come back during cmd itself, sent
    // a chunk at a time; then idle bytes until the reply comes.
    const uint8_t *tx = cmd;
    size_t left = len;
    for (int attempt = 0; attempt < READ_ATTEMPTS; attempt++) {
        size_t n = left > sizeof rx ? sizeof rx : left;
        if (left == 0) {
            tx = idle;
            n = sizeof idle;
        }
        if (!link->transfer(tx, rx, n))
            return false;
        for (size_t i = 0; i < n; i++) {
            if (!fc_parser_feed(&stream, rx[i], out))
                continue;
            if (out->type == wanted) {
                if (show)
                    print_input_event(out);
                skip_events(rx + i + 1, n - i - 1);   // the rest of this transfer
                return true;
            }
            printf("  skipping event:");
            print_input_event(out);
        }
        if (left > 0) {
            tx += n;
            left -= n;
            attempt--;   // sending isn't waiting
            continue;
        }
        pause_1ms();
    }
    fprintf(stderr, "no reply from the card (wiring, SPI mode or firmware?)\n");
    return false;
}

static bool command_and_wait(const Link *link, const uint8_t *cmd, size_t len,
                             FcEventType wanted, FcEvent *out, bool show)
{
    print_bytes("send:", cmd, len);
    return reply_to(link, cmd, len, wanted, out, show);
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
    if (bits & FC_RES_848X480)
        printf(" 848x480");
    if (bits & FC_RES_848X240)
        printf(" 848x240");
    if (bits & FC_RES_424X240)
        printf(" 424x240");
    printf("\n");
}

static bool step_info(const Link *link)
{
    printf("\n== info (0x00)\n");
    uint8_t cmd[8];
    int len = fc_info(cmd, sizeof cmd);
    FcEvent ev;
    if (len < 0 || !command_and_wait(link, cmd, (size_t)len, FC_EV_INFO, &ev, false))
        return false;

    const FcInfo *i = &ev.info;
    printf("  protocol version     %u%s\n", i->protocol_version,
           i->protocol_version == FC_PROTOCOL_VERSION ? "" : " (this program speaks another version!)");
    printf("  mode / resolution    %u / %u%s\n", i->mode, i->resolution,
           i->mode == FC_MODE_GUI ? " (GUI)" : "");
    printf("  total memory         %lu bytes\n", (unsigned long)i->total_memory);
    printf("  available memory     %lu bytes\n", (unsigned long)i->available_memory);
    printf("  largest free block   %lu bytes\n", (unsigned long)i->largest_free_block);
    print_resolutions("single buffer", i->resolutions_single);
    print_resolutions("double buffer", i->resolutions_double);
    printf("  keyboard / mouse     %s / %s\n", i->keyboard_connected ? "yes" : "no",
           i->mouse_connected ? "yes" : "no");
    printf("  output               %s\n", output_name(i->output_type));
    printf("  max SPI clock        %u kHz\n", i->max_spi_clock_khz);
    printf("  max windows          %u%s\n", i->max_windows, i->max_windows ? "" : " (no GUI mode)");
    return true;
}

// 0xF3: a byte sent comes back as an echo event.
static bool step_echo(const Link *link)
{
    printf("\n== echo (0xF3)\n");
    uint8_t cmd[4];
    int len = fc_echo(cmd, sizeof cmd, 0x5A);
    FcEvent ev;
    if (len < 0 || !command_and_wait(link, cmd, (size_t)len, FC_EV_ECHO, &ev, false))
        return false;
    printf("  sent 0x5A, got 0x%02X back: %s\n", ev.echo, ev.echo == 0x5A ? "ok" : "WRONG");
    return ev.echo == 0x5A;
}

// The test picture (picture.c): drawing commands have no reply, so the
// info query afterwards confirms the card got through them.
static bool step_picture(const Link *link)
{
    printf("\n== test picture (drawing commands 0x20-0x27, 0x2E, 0x2F-0x31; images 0x10, 0x12, 0x29-0x2B; "
           "fonts 0x11, 0x13, 0x28)\n");
    uint8_t cmd[4096];
    uint8_t rx[sizeof cmd];
    int len = picture_build(cmd, sizeof cmd);
    if (len < 0) {
        fprintf(stderr, "test picture larger than %zu bytes\n", sizeof cmd);
        return false;
    }
    printf("send: %d bytes\n", len);
    if (!link->transfer(cmd, rx, (size_t)len))
        return false;
    skip_events(rx, (size_t)len);
    return true;
}

static void pause_seconds(double seconds)
{
    struct timespec t = { .tv_sec = (time_t)seconds,
                          .tv_nsec = (long)((seconds - (double)(time_t)seconds) * 1e9) };
    nanosleep(&t, nullptr);
}

static double now_seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

// Paces a frame loop (see BUFFERED_FRAME_SECONDS): waits for the card's
// VSync where the link sees it, otherwise for the next tick of the clock
// (*next: when it is due).
static bool wait_frame(const Link *link, double *next)
{
    if (link->wait_vsync != nullptr)
        return link->wait_vsync();
    *next += BUFFERED_FRAME_SECONDS;
    double wait = *next - now_seconds();
    if (wait > 0)
        pause_seconds(wait);
    else
        *next = now_seconds();   // fell behind: don't try to catch up
    return true;
}

// Sends commands that have no reply; events coming back meanwhile are skipped.
static bool send_commands(const Link *link, const uint8_t *cmd, size_t len)
{
    uint8_t rx[4096];
    if (len > sizeof rx) {
        fprintf(stderr, "%zu command bytes, more than one transfer holds\n", len);
        return false;
    }
    if (!link->transfer(cmd, rx, len))
        return false;
    skip_events(rx, len);
    return true;
}

// Screenshot (0x03, 0x04): the test picture read back as an FVB file, one
// chunk per "next", saved in the current directory (fvb-convert --to-png
// makes a PNG of it). Then a "next" after the end: an empty last chunk.
static bool step_screenshot(const Link *link)
{
    static const char path[] = "fortuna-host-screenshot.fvb";
    printf("\n== screenshot (0x03 start, 0x04 next): the whole screen to %s\n", path);
    uint8_t cmd[16];
    int len = fc_screenshot_start(cmd, sizeof cmd, 0, 0, 0, 0);
    print_bytes("send:", cmd, (size_t)len);
    if (!send_commands(link, cmd, (size_t)len))
        return false;
    FILE *file = fopen(path, "wb");
    if (file == nullptr) {
        perror(path);
        return false;
    }
    len = fc_screenshot_next(cmd, sizeof cmd);
    print_bytes("send (once per chunk):", cmd, (size_t)len);
    uint8_t header[9];
    size_t size = 0;
    long chunks = 0;
    FcEvent ev;
    bool ok = true;
    do {
        if (!reply_to(link, cmd, (size_t)len, FC_EV_SCREENSHOT, &ev, false)) {
            ok = false;
            break;
        }
        const FcScreenshotChunk *c = &ev.screenshot;
        for (size_t i = 0; i < c->length && size + i < sizeof header; i++)
            header[size + i] = c->data[i];
        ok = fwrite(c->data, 1, c->length, file) == c->length;
        size += c->length;
        chunks++;
    } while (ok && !ev.screenshot.last);
    if (fclose(file) != 0)
        ok = false;
    if (!ok) {
        fprintf(stderr, "screenshot: cannot write %s or no reply\n", path);
        return false;
    }
    if (size < sizeof header || header[0] != 'F' || header[1] != 'B') {
        fprintf(stderr, "screenshot: %zu bytes, not an FVB file\n", size);
        return false;
    }
    printf("  %ld chunks, %zu bytes: %ux%u, %s; saved to %s\n", chunks, size,
           header[3] | header[4] << 8, header[5] | header[6] << 8,
           header[8] == 1 ? "RLE" : "raw", path);
    if (!reply_to(link, cmd, (size_t)len, FC_EV_SCREENSHOT, &ev, false))
        return false;
    printf("  next after the end: %u bytes, %s\n", ev.screenshot.length,
           ev.screenshot.last ? "last (as expected)" : "NOT last");
    return ev.screenshot.last && ev.screenshot.length == 0;
}

// Resync pin: half a line command (0x24 takes 9 parameter bytes) leaves the
// card waiting for the rest, so an echo now would be eaten as parameters. A
// resync pulse drops the half command; the echo then comes back.
static bool step_resync(const Link *link)
{
    printf("\n== resync pin\n");
    if (link->resync == nullptr) {
        printf("  skipped: this link has no resync pin\n");
        return true;
    }
    uint8_t half[16];
    int len = fc_line(half, sizeof half, 0, 0, 639, 479, 15);
    len = len / 2;
    print_bytes("send (half a line):", half, (size_t)len);
    if (!send_commands(link, half, (size_t)len))
        return false;
    printf("  resync pulse\n");
    if (!link->resync())
        return false;
    uint8_t cmd[4];
    len = fc_echo(cmd, sizeof cmd, 0xA5);
    FcEvent ev;
    if (len < 0 || !command_and_wait(link, cmd, (size_t)len, FC_EV_ECHO, &ev, false))
        return false;
    printf("  sent 0xA5, got 0x%02X back: %s\n", ev.echo, ev.echo == 0xA5 ? "ok" : "WRONG");
    return ev.echo == 0xA5;
}

// Fragments slot memory on purpose: three images in spare slots, the middle
// one deleted, so the free memory is split. Defragment (0xF4) must join it:
// the info query's largest free block then equals the available memory.
// Nothing on screen changes.
enum { FRAG_SIDE = 40, FRAG_FIRST_SLOT = 1000 };

static bool memory_info(const Link *link, const char *label, FcInfo *info)
{
    uint8_t cmd[8];
    int len = fc_info(cmd, sizeof cmd);
    FcEvent ev;
    if (len < 0 || !command_and_wait(link, cmd, (size_t)len, FC_EV_INFO, &ev, false))
        return false;
    *info = ev.info;
    printf("  %-18s available %lu, largest free block %lu bytes\n", label,
           (unsigned long)info->available_memory, (unsigned long)info->largest_free_block);
    return true;
}

static bool step_defragment(const Link *link)
{
    printf("\n== defragment (0xF4): three %dx%d images in slots %d-%d, the middle one deleted\n",
           FRAG_SIDE, FRAG_SIDE, FRAG_FIRST_SLOT, FRAG_FIRST_SLOT + 2);
    enum { PIXEL_BYTES = FRAG_SIDE * FRAG_SIDE / 2 };
    uint8_t fvb[9 + PIXEL_BYTES] = { 'F', 'B', 1, FRAG_SIDE, 0, FRAG_SIDE, 0, 255, 0 };
    memset(fvb + 9, 0x77, PIXEL_BYTES);
    uint8_t cmd[sizeof fvb + 16];
    for (uint16_t slot = FRAG_FIRST_SLOT; slot < FRAG_FIRST_SLOT + 3; slot++) {
        int len = fc_delete_image(cmd, sizeof cmd, slot);   // left over from an aborted run
        len += fc_upload_image(cmd + len, sizeof cmd - (size_t)len, slot, fvb, sizeof fvb);
        if (!send_commands(link, cmd, (size_t)len))
            return false;
    }
    FcInfo before, after;
    int len = fc_delete_image(cmd, sizeof cmd, FRAG_FIRST_SLOT + 1);
    if (!send_commands(link, cmd, (size_t)len) || !memory_info(link, "fragmented:", &before))
        return false;
    len = fc_defragment(cmd, sizeof cmd);
    if (!send_commands(link, cmd, (size_t)len) || !memory_info(link, "defragmented:", &after))
        return false;
    printf("  %s\n", after.largest_free_block == after.available_memory
                          ? "ok: the free memory is one block"
                          : "WRONG: the free memory is still split");
    len = fc_delete_image(cmd, sizeof cmd, FRAG_FIRST_SLOT);
    len += fc_delete_image(cmd + len, sizeof cmd - (size_t)len, FRAG_FIRST_SLOT + 2);
    return send_commands(link, cmd, (size_t)len);
}

// Reads back the mode with the info query, so a rejected switch shows.
static bool switch_mode(const Link *link, FcMode mode, FcResolution resolution)
{
    uint8_t cmd[8];
    int len = fc_mode_switch(cmd, sizeof cmd, mode, resolution);
    print_bytes("send:", cmd, (size_t)len);
    if (!send_commands(link, cmd, (size_t)len))
        return false;
    len = fc_info(cmd, sizeof cmd);
    FcEvent ev;
    if (!command_and_wait(link, cmd, (size_t)len, FC_EV_INFO, &ev, false))
        return false;
    if (ev.info.mode != mode || ev.info.resolution != resolution) {
        fprintf(stderr, "the card rejected the mode switch (it runs mode %u, resolution %u)\n",
                ev.info.mode, ev.info.resolution);
        return false;
    }
    return true;
}

// A frame that shows a mode's size: white border, 16 color bars across the
// width, and both diagonals, so stretched or cut pixels are easy to spot.
static int mode_frame(uint8_t *buf, size_t max, int16_t w, int16_t h)
{
    size_t len = 0;
    int n = fc_clear(buf, max, 0);
    for (int color = 0; color < 16 && n >= 0; color++) {
        len += (size_t)n;
        int16_t x0 = (int16_t)(color * w / 16);
        int16_t x1 = (int16_t)((color + 1) * w / 16);
        n = fc_rect(buf + len, max - len, x0, (int16_t)(h / 4), (uint16_t)(x1 - x0),
                    (uint16_t)(h / 2), (uint8_t)color, true);
    }
    if (n >= 0) {
        len += (size_t)n;
        n = fc_rect(buf + len, max - len, 0, 0, (uint16_t)w, (uint16_t)h, 15, false);
    }
    if (n >= 0) {
        len += (size_t)n;
        n = fc_line(buf + len, max - len, 0, 0, (int16_t)(w - 1), (int16_t)(h - 1), 14);
    }
    if (n >= 0) {
        len += (size_t)n;
        n = fc_line(buf + len, max - len, 0, (int16_t)(h - 1), (int16_t)(w - 1), 0, 14);
    }
    return n < 0 ? -1 : (int)(len + (size_t)n);
}

// The lower resolutions (mode switch 0x01), each held for a moment. The
// screen is the same in every mode, so the frame must fill it exactly.
static bool step_modes(const Link *link)
{
    static const struct {
        FcResolution resolution;
        int16_t width, height;
        const char *name;
    } modes[] = {
        { FC_RESOLUTION_640X240, 640, 240, "640x240" },
        { FC_RESOLUTION_320X240, 320, 240, "320x240" },
    };
    for (size_t i = 0; i < sizeof modes / sizeof modes[0]; i++) {
        printf("\n== mode switch (0x01): %s, single buffer\n", modes[i].name);
        if (!switch_mode(link, FC_MODE_SINGLE, modes[i].resolution))
            return false;
        uint8_t cmd[512];
        int len = mode_frame(cmd, sizeof cmd, modes[i].width, modes[i].height);
        if (len < 0 || !send_commands(link, cmd, (size_t)len))
            return false;
        pause_seconds(MODE_SHOW_SECONDS);
    }
    return true;
}

static bool read_info(const Link *link, FcInfo *info)
{
    uint8_t cmd[8];
    int len = fc_info(cmd, sizeof cmd);
    FcEvent ev;
    if (len < 0 || !command_and_wait(link, cmd, (size_t)len, FC_EV_INFO, &ev, false))
        return false;
    *info = ev.info;
    return true;
}

// Monitor aspect ratio (0x02), read back with the info query: 16:9 offers
// the 16:9 resolutions, 4:3 doesn't.
static bool set_aspect(const Link *link, FcAspect aspect)
{
    uint8_t cmd[4];
    int len = fc_aspect_ratio(cmd, sizeof cmd, aspect);
    print_bytes("send:", cmd, (size_t)len);
    FcInfo info;
    if (!send_commands(link, cmd, (size_t)len) || !read_info(link, &info))
        return false;
    bool wide = (info.resolutions_single & FC_RES_848X480) != 0;
    if (wide != (aspect == FC_ASPECT_16_9)) {
        fprintf(stderr, "the card rejected the aspect ratio (16:9 resolutions %s)\n",
                wide ? "still offered" : "not offered");
        return false;
    }
    return true;
}

// 16:9 monitors (0x02, tasks 14.3 and 14.4): the 16:9 resolutions on an
// 848x480 signal, then 640x480 pillarboxed on it (black bars left and
// right). The card goes back to the aspect ratio it had, so a 16:9 monitor
// stays 16:9. On a 4:3 monitor the 16:9 frames look squeezed.
static bool step_wide(const Link *link)
{
    FcInfo info;
    if (!read_info(link, &info))
        return false;
    bool was_wide = (info.resolutions_single & FC_RES_848X480) != 0;
    printf("\n== aspect ratio (0x02): 16:9 (the card was %s)\n", was_wide ? "16:9" : "4:3");
    if (!set_aspect(link, FC_ASPECT_16_9))
        return false;
    static const struct {
        FcResolution resolution;
        int16_t width, height;
        const char *name;
    } modes[] = {
        { FC_RESOLUTION_848X480, 848, 480, "848x480" },
        { FC_RESOLUTION_848X240, 848, 240, "848x240" },
        { FC_RESOLUTION_424X240, 424, 240, "424x240" },
        { FC_RESOLUTION_640X480, 640, 480, "640x480, pillarboxed" },
    };
    for (size_t i = 0; i < sizeof modes / sizeof modes[0]; i++) {
        printf("\n== mode switch (0x01): %s, single buffer\n", modes[i].name);
        if (!switch_mode(link, FC_MODE_SINGLE, modes[i].resolution))
            return false;
        uint8_t cmd[512];
        int len = mode_frame(cmd, sizeof cmd, modes[i].width, modes[i].height);
        if (len < 0 || !send_commands(link, cmd, (size_t)len))
            return false;
        pause_seconds(MODE_SHOW_SECONDS);
    }
    if (was_wide)
        return true;
    printf("\n== aspect ratio (0x02): back to 4:3\n");
    return set_aspect(link, FC_ASPECT_4_3);
}

// Set focus (0x93, task 17.7), live: window 2 gets the focus and is raised
// over window 7; "focus changed" comes first, then the Exposes of what was
// covered (printed; the host doesn't repaint, so they show as window 2's
// white background).
static bool step_gui_focus(const Link *link)
{
    printf("\n== set focus (0x93): window 2, raised over window 7\n");
    uint8_t cmd[16];
    int len = fc_set_focus(cmd, sizeof cmd, 2);
    FcEvent ev;
    if (!command_and_wait(link, cmd, (size_t)len, FC_EV_FOCUS_CHANGED, &ev, true))
        return false;
    len = fc_echo(cmd, sizeof cmd, 0x19);
    if (!command_and_wait(link, cmd, (size_t)len, FC_EV_ECHO, &ev, false))
        return false;
    pause_seconds(MODE_SHOW_SECONDS);
    return true;
}

// Configure (0x92, task 17.6), live: window 7 (the default-size one) slides
// right and down in 8-pixel steps; the card copies its pixels, so it gets
// Exposes only where it comes out from under the other windows, and the
// windows it uncovers get theirs (printed, an echo marks their end). Then it
// shrinks: a resize exposes all of it. The host doesn't repaint here: the
// Exposes show as the windows' background colors.
static bool step_gui_configure(const Link *link, int x, int y, int w, int h)
{
    enum { WINDOW = 7, STEPS = 12 };
    printf("\n== configure window (0x92): window 7 slides (its pixels are copied), then "
           "shrinks (exposed whole)\n");
    uint8_t cmd[64];
    for (int i = 1; i <= STEPS; i++) {
        int len = fc_configure_window(cmd, sizeof cmd, WINDOW, (int16_t)(x + 8 * i),
                                      (int16_t)(y + 4 * i), (uint16_t)w, (uint16_t)h);
        if (!send_commands(link, cmd, (size_t)len))
            return false;
        pause_seconds(0.05);
    }
    int len = fc_configure_window(cmd, sizeof cmd, WINDOW, (int16_t)(x + 8 * STEPS),
                                  (int16_t)(y + 4 * STEPS), (uint16_t)(w / 2), (uint16_t)(h / 2));
    len += fc_echo(cmd + len, sizeof cmd - (size_t)len, 0x18);
    FcEvent ev;
    if (!command_and_wait(link, cmd, (size_t)len, FC_EV_ECHO, &ev, false))
        return false;
    pause_seconds(MODE_SHOW_SECONDS);
    return step_gui_focus(link);
}

// Placement by the card and the default size (task 17.5): a framed window
// created with neither position nor size; the card answers "configured"
// (the next place in the cascade, half the screen) before its Exposes, and
// the host paints the frame to that size.
static bool step_gui_default_size(const Link *link)
{
    printf("\n== create window (0x90) placed by the card, default size: \"configured\" "
           "first, then the host paints to that size\n");
    enum { WINDOW = 7 };
    static const FcInsets frame = { .top = 18, .left = 3, .bottom = 3, .right = 3 };
    uint8_t cmd[512];
    int len = fc_create_window(cmd, sizeof cmd,
                               &(FcWindow){ .id = WINDOW, .x = FC_PLACE_AUTO, .y = FC_PLACE_AUTO,
                                            .background = 15, .insets = frame });
    FcEvent ev;
    if (!command_and_wait(link, cmd, (size_t)len, FC_EV_CONFIGURED, &ev, true))
        return false;
    const FcConfigured *c = &ev.configured;
    if (ev.window != WINDOW || c->w == 0 || c->h == 0) {
        fprintf(stderr, "configured: window %u %ux%u, expected window %u with a size\n",
                ev.window, c->w, c->h, WINDOW);
        return false;
    }
    len = fc_set_target(cmd, sizeof cmd, WINDOW, FC_PART_FRAME);
    len += fc_rect(cmd + len, sizeof cmd - (size_t)len, 0, 0, c->w, c->h, 1, true);
    len += fc_rect(cmd + len, sizeof cmd - (size_t)len, 0, 0, c->w, c->h, 0, false);
    char title[48];
    snprintf(title, sizeof title, "Default size %ux%u at %d,%d", c->w, c->h, c->x, c->y);
    len += fc_text(cmd + len, sizeof cmd - (size_t)len, 6, 2, FC_FONT_FORTUNA, 15,
                   FC_TRANSPARENT, title, (uint16_t)strlen(title));
    len += fc_set_target(cmd + len, sizeof cmd - (size_t)len, WINDOW, FC_PART_CLIENT);
    len += fc_circle(cmd + len, sizeof cmd - (size_t)len, (int16_t)((c->w - 6) / 2),
                     (int16_t)((c->h - 21) / 2), 60, 9, true);
    if (!send_commands(link, cmd, (size_t)len))
        return false;
    pause_seconds(MODE_SHOW_SECONDS);
    return step_gui_configure(link, c->x, c->y, c->w, c->h);
}

// GUI windows (tasks 17.3, 17.4, 17.12): create (0x90) and destroy (0x91), frames
// drawn through set target on the frame, set insets (0x95), drawing clipped
// to each part and to what shows, and the Exposes they bring, printed
// (an echo marks their end). Same bytes as tests/reference/skeleton_gui.png.
static bool step_gui_windows(const Link *link)
{
    printf("\n== create window (0x90), destroy window (0x91), set insets (0x95), set clip "
           "(0x9A): two framed windows and a popup, drawing clipped; window 2 gets its frame "
           "late; a window passes by, the host repaints what it uncovered; a label in window 2 "
           "is cut at its box\n");
    uint8_t cmd[4096];
    int len = gui_picture_build(cmd, sizeof cmd);
    if (len < 0 || !send_commands(link, cmd, (size_t)len))
        return false;
    len = fc_echo(cmd, sizeof cmd, 0x17);
    FcEvent ev;
    if (!command_and_wait(link, cmd, (size_t)len, FC_EV_ECHO, &ev, false))
        return false;
    pause_seconds(MODE_SHOW_SECONDS);
    return step_gui_default_size(link);
}

// GUI mode (task 17.2): the mode switch's root and its Expose, then the
// root's client area as the target (the whole screen) and its frame (empty:
// nothing shows), and a window that doesn't exist (no target: the card
// drops the drawing and logs it).
static bool step_gui(const Link *link)
{
    printf("\n== GUI mode (0x01 mode 3): the root and its Expose\n");
    FcInfo info;
    if (!read_info(link, &info))
        return false;
    if (info.max_windows == 0) {
        printf("  the card has no GUI mode (max windows 0): skipped\n");
        return true;
    }
    uint8_t cmd[512];
    int len = fc_mode_switch(cmd, sizeof cmd, FC_MODE_GUI, FC_RESOLUTION_640X480);
    FcEvent ev;
    if (!command_and_wait(link, cmd, (size_t)len, FC_EV_EXPOSE, &ev, true))
        return false;

    printf("\n== set target (0x94): the root's client area, the whole screen\n");
    len = fc_set_target(cmd, sizeof cmd, 0, FC_PART_CLIENT);
    int n = mode_frame(cmd + len, sizeof cmd - (size_t)len, 640, 480);
    if (n < 0 || !send_commands(link, cmd, (size_t)(len + n)))
        return false;

    printf("\n== set target (0x94): the root's frame, empty: the red box doesn't show\n");
    len = fc_set_target(cmd, sizeof cmd, 0, FC_PART_FRAME);
    len += fc_rect(cmd + len, sizeof cmd - (size_t)len, 280, 200, 80, 80, 8, true);
    print_bytes("send:", cmd, (size_t)len);
    if (!send_commands(link, cmd, (size_t)len))
        return false;

    printf("\n== set target (0x94): window 7, which doesn't exist: no target, the card drops "
           "the box (and logs it)\n");
    len = fc_set_target(cmd, sizeof cmd, 7, FC_PART_CLIENT);
    len += fc_rect(cmd + len, sizeof cmd - (size_t)len, 280, 200, 80, 80, 8, true);
    len += fc_set_target(cmd + len, sizeof cmd - (size_t)len, 0, FC_PART_CLIENT);
    print_bytes("send:", cmd, (size_t)len);
    if (!send_commands(link, cmd, (size_t)len) || !read_info(link, &info))
        return false;
    if (info.mode != FC_MODE_GUI) {
        fprintf(stderr, "the card left GUI mode (mode %u)\n", info.mode);
        return false;
    }
    pause_seconds(MODE_SHOW_SECONDS);
    return step_gui_windows(link);
}

// Scroll (0x2E) live: the picture travels up, left, down and right, one
// step per VSync (0x2C in single buffer waits for it), so it ends where it
// started with black edges. The odd horizontal step takes the slowest path.
static bool step_scroll(const Link *link)
{
    static const struct {
        int16_t dx, dy;
        const char *name;
    } moves[] = {
        { 0, 2, "up" }, { 3, 0, "left" }, { 0, -2, "down" }, { -3, 0, "right" },
    };
    enum { STEPS = 30 };
    printf("\n== scroll (0x2E): %d steps up, left, down, right\n", STEPS);
    for (size_t m = 0; m < sizeof moves / sizeof moves[0]; m++) {
        uint8_t cmd[16];
        int len = fc_scroll(cmd, sizeof cmd, moves[m].dx, moves[m].dy, 0);
        len += fc_swap(cmd + len, sizeof cmd - (size_t)len);
        printf("  %s, %d times\n", moves[m].name, STEPS);
        print_bytes("send:", cmd, (size_t)len);
        double next = now_seconds();
        for (int i = 0; i < STEPS; i++)
            if (!send_commands(link, cmd, (size_t)len) || !wait_frame(link, &next))
                return false;
    }
    return true;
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
        events += skip_events(rx, (size_t)len);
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
        printf("  %ld events skipped\n", events);
    return true;
}

// The same shapes in 640x480 with double buffer: each frame is cleared,
// drawn off screen and swapped in (0x2C), so nothing flickers or tears.
static bool step_buffered_animation(const Link *link, int seconds)
{
    printf("\n== mode switch (0x01): 640x480, double buffer\n");
    if (!switch_mode(link, FC_MODE_DOUBLE, FC_RESOLUTION_640X480))
        return false;
    printf("\n== double-buffered animation (%d s, clear + shapes + swap 0x2C, %s, "
           "FPS overlay 0x2D)\n",
           seconds, link->wait_vsync != nullptr ? "one frame per VSync" : "59 frames/s");
    uint8_t fps[2];
    if (!send_commands(link, fps, (size_t)fc_show_fps(fps, sizeof fps, true)))
        return false;
    Animation anim;
    animation_init(&anim);
    uint8_t cmd[512];
    long frames = 0, bytes = 0;
    double begin = now_seconds();
    double next = begin;
    while (now_seconds() - begin < seconds) {
        int len = animation_frame_buffered(&anim, cmd, sizeof cmd);
        if (len < 0) {
            fprintf(stderr, "animation frame larger than %zu bytes\n", sizeof cmd);
            return false;
        }
        if (!send_commands(link, cmd, (size_t)len))
            return false;
        frames++;
        bytes += len;
        if (!wait_frame(link, &next))
            return false;
    }
    print_rate("total", frames, bytes, now_seconds() - begin);
    return send_commands(link, fps, (size_t)fc_show_fps(fps, sizeof fps, false));
}

// Input in GUI mode (task 17.7), live, on the windows the GUI steps left:
// a click raises and focuses a window (popups are only raised), keys go to
// the focused window, and every event is printed with its window and part
// (window 2 also gets motion events, 0x96). A click on a close box (frame
// button 0, task 17.8) released inside it closes that window, as a window
// manager would. Dragging a title bar moves the window (the card does it,
// task 17.9): "configured" at the release, Esc during the drag puts it
// back. Dragging the bottom-right corner or the right or bottom border
// shows the card's rubber band (task 17.10); at the release the card
// sends "resize requested" and this step answers with configure, as a
// window manager would; Esc during the drag cancels. This step doesn't
// repaint: what a drag or a resize uncovers or exposes shows the windows'
// backgrounds (their Exposes are printed). Ends on Esc or after `seconds`.
static bool step_gui_input(const Link *link, int seconds)
{
    printf("\n== GUI input: for %d s or until Esc; click the windows (raised and focused), "
           "type, hold a button and drag out of a window (the grab), click a close box "
           "(press, slide off and release to cancel), drag a title bar (Esc during the drag "
           "puts it back), drag the bottom-right corner or the right or bottom border to "
           "resize (Esc cancels); exposed areas aren't repainted\n", seconds);
    uint8_t cmd[8];
    int len = fc_motion_events(cmd, sizeof cmd, 2, true);
    print_bytes("send:", cmd, (size_t)len);
    if (!send_commands(link, cmd, (size_t)len))
        return false;
    uint8_t idle[READ_CHUNK], rx[READ_CHUNK];
    memset(idle, 0xFF, sizeof idle);
    double end = now_seconds() + seconds;
    bool quit = false;
    while (now_seconds() < end && !quit) {
        if (!link->transfer(idle, rx, sizeof idle))
            return false;
        // Answers (close, configure) are sent after the chunk is parsed:
        // the bytes received with them come after these.
        uint8_t answer[sizeof rx];
        size_t answered = 0;
        FcEvent ev;
        for (size_t i = 0; i < sizeof rx; i++) {
            if (!fc_parser_feed(&stream, rx[i], &ev))
                continue;
            print_input_event(&ev);
            quit |= ev.type == FC_EV_KEYBOARD && ev.pressed && ev.key.hid == 0x29;   // Esc
            int n = 0;
            if (ev.type == FC_EV_FRAME_BUTTON && !ev.pressed && ev.frame_button.inside
                && ev.frame_button.button == 0)
                n = fc_destroy_window(answer + answered, sizeof answer - answered, ev.window);
            if (ev.type == FC_EV_RESIZE_REQUESTED) {
                const FcResizeRequested *r = &ev.resize_requested;
                n = fc_configure_window(answer + answered, sizeof answer - answered, ev.window,
                                        r->x, r->y, r->w, r->h);
            }
            if (n > 0)
                answered += (size_t)n;
        }
        if (answered > 0) {
            print_bytes("send:", answer, answered);
            if (!send_commands(link, answer, answered))
                return false;
        }
        pause_seconds(0.01);
    }
    return true;
}

// The playground (playground.h): a shape to move with the keyboard and drag
// with the mouse, double-buffered at 640x480, while every event is printed
// as it arrives. Ends on Esc or
// after `seconds`; then motion events go off again and the pointer stays.
static bool step_input(const Link *link, int seconds)
{
    printf("\n== input (0xF2 pointer, 0x96 motion events): for %d s or until Esc\n", seconds);
    printf("  arrows move (Shift: slowly), Space/right click: color, Tab: shape,\n"
           "  left drag: move, wheel: size\n");
    if (!switch_mode(link, FC_MODE_DOUBLE, FC_RESOLUTION_640X480))
        return false;
    uint8_t cmd[128];
    int len = fc_pointer(cmd, sizeof cmd, true);
    len += fc_motion_events(cmd + len, sizeof cmd - (size_t)len, 0, true);
    print_bytes("send:", cmd, (size_t)len);
    if (!send_commands(link, cmd, (size_t)len))
        return false;

    Playground play;
    playground_init(&play, 640, 480);
    uint8_t idle[READ_CHUNK];
    uint8_t rx[sizeof cmd];
    memset(idle, 0xFF, sizeof idle);
    long events = 0;
    double now = now_seconds();
    double end = now + seconds;
    double next_frame = now;
    while (now < end && !play.quit) {
        // A frame when the shape changed, at most one per VSync (the card
        // holds commands after a swap until then); idle bytes otherwise.
        // Events come back either way.
        len = 0;
        if (now >= next_frame) {
            len = playground_draw(&play, cmd, sizeof cmd);
            if (len > 0)
                next_frame = now + BUFFERED_FRAME_SECONDS;
        }
        if (len < 0) {
            fprintf(stderr, "playground frame larger than %zu bytes\n", sizeof cmd);
            return false;
        }
        const uint8_t *tx = len > 0 ? cmd : idle;
        size_t n = len > 0 ? (size_t)len : sizeof idle;
        if (!link->transfer(tx, rx, n))
            return false;
        FcEvent ev;
        for (size_t i = 0; i < n; i++)
            if (fc_parser_feed(&stream, rx[i], &ev)) {
                print_input_event(&ev);
                playground_event(&play, &ev);
                events++;
            }
        pause_seconds(0.005);
        double later = now_seconds();
        playground_tick(&play, later - now);
        now = later;
    }
    printf("  %ld events%s\n", events, play.quit ? ", ended by Esc" : "");

    len = fc_motion_events(cmd, sizeof cmd, 0, false);
    print_bytes("send:", cmd, (size_t)len);
    return send_commands(link, cmd, (size_t)len);
}

// One frame of the game step: squares bouncing in the window's client area
// (254 x 97), drawn into its back buffer and swapped in.
enum { GAME_SQUARES = 12, GAME_W = 254, GAME_H = 97, GAME_SIZE = 16 };

typedef struct {
    int x, y, dx, dy;
} Square;

static int game_frame(Square *sq, uint8_t *buf, size_t max)
{
    int len = fc_set_target(buf, max, GUI_PICTURE_GAME, FC_PART_CLIENT);
    len += fc_clear(buf + len, max - (size_t)len, 0);
    for (int i = 0; i < GAME_SQUARES; i++) {
        Square *s = &sq[i];
        s->x += s->dx;
        s->y += s->dy;
        if (s->x < 0 || s->x > GAME_W - GAME_SIZE)
            s->dx = -s->dx;
        if (s->y < 0 || s->y > GAME_H - GAME_SIZE)
            s->dy = -s->dy;
        len += fc_rect(buf + len, max - (size_t)len, (int16_t)s->x, (int16_t)s->y, GAME_SIZE,
                       GAME_SIZE, (uint8_t)(9 + i % 7), true);
    }
    len += fc_swap_window(buf + len, max - (size_t)len, GUI_PICTURE_GAME);
    return len;
}

// Protocol version 5: the GUI picture's double-buffered window animated,
// one frame per VSync, paced by "frame shown" events (0x9D) instead of an
// echo round trip: one frame is always waiting on the card for the next
// VSync while the host builds the one after. The VSync counts show the
// VSyncs missed.
static bool step_game_window(const Link *link, int seconds)
{
    printf("\n== double-buffered window (0x9B), swap window (0x9C), frame events (0x9D): "
           "%d s of squares in the \"Double buffer\" window, paced by \"frame shown\"\n",
           seconds);
    FcInfo info;
    if (!read_info(link, &info))
        return false;
    if (!info.window_double_buffer) {
        printf("  the card has no double-buffered windows: skipped\n");
        return true;
    }
    uint8_t cmd[512];
    int len = fc_frame_events(cmd, sizeof cmd, GUI_PICTURE_GAME, true);
    print_bytes("send:", cmd, (size_t)len);
    if (!send_commands(link, cmd, (size_t)len))
        return false;
    Square sq[GAME_SQUARES];
    for (int i = 0; i < GAME_SQUARES; i++)
        sq[i] = (Square){ 10 + i * 19, 5 + i * 7, 1 + i % 3, 1 + (i + 1) % 2 };
    // One frame ahead: its swap waits on the card for the next VSync.
    len = game_frame(sq, cmd, sizeof cmd);
    if (!send_commands(link, cmd, (size_t)len))
        return false;
    long frames = 0, bytes = 0, missed = 0;
    int last = -1;
    double begin = now_seconds();
    while (now_seconds() - begin < seconds) {
        len = game_frame(sq, cmd, sizeof cmd);
        FcEvent ev;
        if (!reply_to(link, cmd, (size_t)len, FC_EV_FRAME_SHOWN, &ev, false))
            return false;
        if (last >= 0)
            missed += (uint16_t)(ev.frame_shown.vsync - last) - 1;
        last = ev.frame_shown.vsync;
        frames++;
        bytes += len;
    }
    double took = now_seconds() - begin;
    print_rate("total", frames, bytes, took);
    printf("  %ld VSyncs missed, %d bytes per frame\n", missed, len);
    len = fc_frame_events(cmd, sizeof cmd, GUI_PICTURE_GAME, false);
    return send_commands(link, cmd, (size_t)len);
}

bool skeleton_run(const Link *link, int animate_seconds, int input_seconds)
{
    fc_parser_init(&stream);
    // The card keeps its mode between runs, and the previous run ended in
    // double buffer, where drawing goes to the hidden back buffer.
    printf("\n== mode switch (0x01): 640x480, single buffer\n");
    if (!switch_mode(link, FC_MODE_SINGLE, FC_RESOLUTION_640X480))
        return false;
    if (!step_picture(link) || !step_info(link) || !step_screenshot(link) || !step_echo(link)
        || !step_resync(link) ||
        !step_defragment(link) || !step_scroll(link))
        return false;
    if (animate_seconds > 0 && !step_animation(link, animate_seconds))
        return false;
    if (!step_modes(link) || !step_wide(link) || !step_gui(link))
        return false;
    if (animate_seconds > 0 && !step_game_window(link, animate_seconds))
        return false;
    if (input_seconds > 0 && !step_gui_input(link, input_seconds))
        return false;
    if (animate_seconds > 0 && !step_buffered_animation(link, animate_seconds))
        return false;
    if (input_seconds > 0 && !step_input(link, input_seconds))
        return false;
    // Leave the card as it starts: in terminal mode (the resolution bits
    // are ignored; the info query reports 640x480).
    printf("\n== mode switch (0x01): terminal\n");
    return switch_mode(link, FC_MODE_TERMINAL, FC_RESOLUTION_640X480);
}
