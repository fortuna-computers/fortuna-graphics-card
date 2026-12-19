// C side of the page (shell.html).
//
// Event decoding: the page feeds every byte it receives from the card, and
// the client library's parser turns them into events, returned as readable
// text. Keeps the event format in one place (client/fortuna_client.c)
// instead of a second decoder in JavaScript.
#include "fortuna_client.h"

#include <emscripten.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

// The page writes FcPoint and FcPixel arrays straight into the wasm heap
// (writeList in shell.html), so it relies on this layout.
static_assert(sizeof(FcPoint) == 4 && offsetof(FcPoint, y) == 2);
static_assert(sizeof(FcPixel) == 6 && offsetof(FcPixel, y) == 2 && offsetof(FcPixel, color) == 4);
static_assert(sizeof(FcZone) == 10 && offsetof(FcZone, y2) == 6 && offsetof(FcZone, action) == 8);

// Advanced image (0x2A) for the page: FcImageOptions as plain arguments,
// so the page needn't write the struct into the heap.
EMSCRIPTEN_KEEPALIVE
int page_image_advanced(uint8_t *buf, size_t max, int16_t x, int16_t y, uint16_t slot,
                        bool flip_h, bool flip_v, uint8_t rotation, bool region, uint16_t rx,
                        uint16_t ry, uint16_t rw, uint16_t rh)
{
    FcImageOptions opt = { .flip_h = flip_h, .flip_v = flip_v, .rotation = (FcRotation)(rotation & 3),
                           .region = region, .rx = rx, .ry = ry, .rw = rw, .rh = rh };
    return fc_image_advanced(buf, max, x, y, slot, &opt);
}

// Create window (0x90) for the page: FcWindow as plain arguments.
EMSCRIPTEN_KEEPALIVE
int page_create_window(uint8_t *buf, size_t max, uint16_t id, int16_t x, int16_t y, uint16_t w,
                       uint16_t h, uint8_t background, uint8_t flags, uint16_t top, uint16_t left,
                       uint16_t bottom, uint16_t right)
{
    FcWindow window = { .id = id, .x = x, .y = y, .w = w, .h = h, .background = background,
                        .flags = flags, .insets = { top, left, bottom, right } };
    return fc_create_window(buf, max, &window);
}

// Set insets (0x95) for the page: FcInsets as plain arguments.
EMSCRIPTEN_KEEPALIVE
int page_set_insets(uint8_t *buf, size_t max, uint16_t window, uint16_t top, uint16_t left,
                    uint16_t bottom, uint16_t right)
{
    return fc_set_insets(buf, max, window, (FcInsets){ top, left, bottom, right });
}

static FcParser parser;

// Appends formatted text to out (capacity max, current length *len);
// text that doesn't fit is cut off.
[[gnu::format(printf, 4, 5)]]
static void append(char *out, int max, int *len, const char *fmt, ...)
{
    if (*len >= max - 1)
        return;
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(out + *len, (size_t)(max - *len), fmt, args);
    va_end(args);
    if (n > 0)
        *len = n < max - *len ? *len + n : max - 1;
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

static void append_resolutions(char *out, int max, int *len, const char *label, uint8_t bits)
{
    append(out, max, len, "  %-20s", label);
    if (bits == 0)
        append(out, max, len, " none");
    if (bits & FC_RES_640X480)
        append(out, max, len, " 640x480");
    if (bits & FC_RES_640X240)
        append(out, max, len, " 640x240");
    if (bits & FC_RES_320X240)
        append(out, max, len, " 320x240");
    append(out, max, len, "\n");
}

static void append_info(char *out, int max, int *len, const FcInfo *i)
{
    append(out, max, len, "info event\n");
    append(out, max, len, "  protocol version     %u\n", i->protocol_version);
    append(out, max, len, "  mode / resolution    %u / %u%s\n", i->mode, i->resolution,
           i->mode == FC_MODE_GUI ? " (GUI)" : "");
    append(out, max, len, "  total memory         %lu bytes\n", (unsigned long)i->total_memory);
    append(out, max, len, "  available memory     %lu bytes\n", (unsigned long)i->available_memory);
    append(out, max, len, "  largest free block   %lu bytes\n", (unsigned long)i->largest_free_block);
    append_resolutions(out, max, len, "single buffer", i->resolutions_single);
    append_resolutions(out, max, len, "double buffer", i->resolutions_double);
    append(out, max, len, "  keyboard / mouse     %s / %s\n", i->keyboard_connected ? "yes" : "no",
           i->mouse_connected ? "yes" : "no");
    append(out, max, len, "  output               %s\n", output_name(i->output_type));
    append(out, max, len, "  max SPI clock        %u kHz\n", i->max_spi_clock_khz);
    append(out, max, len, "  max windows          %u%s\n", i->max_windows,
           i->max_windows ? "" : " (no GUI mode)");
}

static const char *part_name(FcPart part)
{
    return part == FC_PART_CLIENT ? "client" : part == FC_PART_FRAME ? "frame" : "part ?";
}

static void append_modifiers(char *out, int max, int *len, uint8_t modifiers)
{
    static const char *const names[] = { "Shift", "Ctrl", "Alt", "Super" };
    for (int i = 0; i < 4; i++)
        if (modifiers & (1 << i))
            append(out, max, len, " +%s", names[i]);
}

static void append_event(char *out, int max, int *len, const FcEvent *ev)
{
    switch (ev->type) {
    case FC_EV_KEYBOARD: {
        const FcKey *k = &ev->key;
        append(out, max, len, "key 0x%02X %s", k->hid, ev->pressed ? "pressed" : "released");
        if (k->ch >= 0x20 && k->ch < 0x7F)
            append(out, max, len, ", char '%c'", (char)k->ch);
        else if (k->ch > 0x7F)
            append(out, max, len, ", char U+%04lX", (unsigned long)k->ch);
        else if (k->ch != 0)
            append(out, max, len, ", control char 0x%02lX", (unsigned long)k->ch);
        append(out, max, len, ", window %u", ev->window);
        append_modifiers(out, max, len, ev->modifiers);
        append(out, max, len, "\n");
        break;
    }
    case FC_EV_INFO:
        append_info(out, max, len, &ev->info);
        break;
    case FC_EV_ECHO:
        append(out, max, len, "echo event: 0x%02X\n", ev->echo);
        break;
    case FC_EV_MOUSE_BUTTON: {
        static const char *const names[] = { "left", "right", "middle", "wheel up", "wheel down" };
        const FcMouseButton *b = &ev->mouse_button;
        const char *name = b->button < 5 ? names[b->button] : "unknown";
        append(out, max, len, "mouse button %u (%s) %s at %d,%d in window %u %s%s\n", b->button,
               name, ev->pressed ? "pressed" : "released", b->x, b->y, ev->window,
               part_name(ev->part), b->double_click ? " (double click)" : "");
        break;
    }
    case FC_EV_MOUSE_MOTION: {
        const FcMouseMotion *m = &ev->mouse_motion;
        append(out, max, len, "mouse motion to %d,%d (moved %d,%d), buttons 0x%02X, in window %u %s\n",
               m->x, m->y, m->dx, m->dy, m->buttons, ev->window, part_name(ev->part));
        break;
    }
    case FC_EV_EXPOSE: {
        const FcExpose *e = &ev->expose;
        append(out, max, len, "expose window %u %s: %d,%d %ux%u, %u more\n", ev->window,
               part_name(ev->part), e->x, e->y, e->w, e->h, e->count);
        break;
    }
    case FC_EV_CONFIGURED: {
        const FcConfigured *c = &ev->configured;
        append(out, max, len, "configured window %u: %d,%d %ux%u (chosen by the card)\n",
               ev->window, c->x, c->y, c->w, c->h);
        break;
    }
    case FC_EV_RESIZE_REQUESTED: {
        const FcResizeRequested *r = &ev->resize_requested;
        append(out, max, len, "resize requested for window %u: %d,%d %ux%u\n", ev->window, r->x,
               r->y, r->w, r->h);
        break;
    }
    case FC_EV_FRAME_BUTTON:
        append(out, max, len, "frame button %u %s in window %u", ev->frame_button.button,
               !ev->pressed ? (ev->frame_button.inside ? "released inside" : "released outside")
                            : "pressed",
               ev->window);
        append_modifiers(out, max, len, ev->modifiers);
        append(out, max, len, "\n");
        break;
    case FC_EV_FOCUS_CHANGED:
        append(out, max, len, "focus changed: window %u (was %u)\n", ev->window,
               ev->focus_changed.previous);
        break;
    case FC_EV_FRAME_SHOWN:
        append(out, max, len, "frame shown: window %u at VSync %u\n", ev->window,
               ev->frame_shown.vsync);
        break;
    case FC_EV_ASPECT_CHANGED:
        append(out, max, len, "aspect ratio changed in the setup menu: %s\n",
               ev->aspect == FC_ASPECT_16_9 ? "16:9" : "4:3");
        break;
    case FC_EV_SCREENSHOT: {
        const FcScreenshotChunk *c = &ev->screenshot;
        append(out, max, len, "screenshot chunk: %u bytes%s", c->length,
               c->last ? ", last" : "");
        if (c->length >= 2 && c->data[0] == 'F' && c->data[1] == 'B')
            append(out, max, len, " (FVB header)");
        append(out, max, len, "\n");
        break;
    }
    case FC_EV_ERROR:
        append(out, max, len, "unexpected byte 0x%02X (stream out of sync?)\n", ev->error_byte);
        break;
    default:
        append(out, max, len, "event of type %d (not decoded yet)\n", ev->type);
        break;
    }
}

EMSCRIPTEN_KEEPALIVE void page_events_init(void)
{
    fc_parser_init(&parser);
}

// Feeds n received bytes; writes the events they complete into out as text
// (NUL-terminated, cut off at max) and returns its length (0 = no event).
EMSCRIPTEN_KEEPALIVE int page_events_feed(const uint8_t *bytes, int n, char *out, int max)
{
    int len = 0;
    if (max > 0)
        out[0] = '\0';
    FcEvent ev;
    for (int i = 0; i < n; i++)
        if (fc_parser_feed(&parser, bytes[i], &ev))
            append_event(out, max, &len, &ev);
    return len;
}
