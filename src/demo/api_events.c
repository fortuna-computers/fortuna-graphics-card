// API reference, events: what the card sends back to the host, and the
// client library's parser. Each example's bytes are built with the card's
// own event types and flags (comm/events.h) and fed to fc_parser_feed, and the
// picture shows what the parser made of them, so all three agree.
#include "api_doc.h"
#include "api_funcs.h"
#include "comm/events.h"
#include "fortuna_client.h"
#include "gfx.h"

#include <stdio.h>

static const char *bool_text(bool b)
{
    return b ? "true" : "false";
}

// ---- The parser ----------------------------------------------------------------

static void parser_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = 0;
    api_put8(ex, EVENT_IDLE);
    api_put8(ex, EVENT_IDLE);
    api_put_event_start(ex, EVENT_MOUSE_BUTTON, true, 0);
    api_put16(ex, 0);
    api_put8(ex, FC_PART_CLIENT);
    api_put8(ex, FC_BUTTON_LEFT);
    api_put16(ex, 100);
    api_put16(ex, 50);
    api_put8(ex, EVENT_IDLE);
    snprintf(ex->call, sizeof ex->call,
             "while (receiving) if (fc_parser_feed(&p, byte, &ev)) handle(&ev);");
    api_field(ex, "idle", 1);
    api_field(ex, "idle", 1);
    api_field(ex, "type", 1);
    api_field(ex, "flags", 1);
    api_field(ex, "window", 2);
    api_field(ex, "part", 1);
    api_field(ex, "button", 1);
    api_field(ex, "x", 2);
    api_field(ex, "y", 2);
    api_field(ex, "idle", 1);
    // The second byte of every event, bit by bit.
    api_label(fb, ox, oy, 16, 6, "type byte, then flags:");
    for (int bit = 7; bit >= 0; bit--) {
        int x = 16 + (7 - bit) * 30;
        uint8_t c = bit >= 5 ? C_NAVY : bit == 4 ? C_GREEN : C_BLUE;
        fb_fill_rect(fb, (int16_t)(ox + x), (int16_t)(oy + 26), 28, 18, c);
        char n[4];
        snprintf(n, sizeof n, "%d", bit);
        gfx_text(fb, ox + x + 11, oy + 28, gfx_fortuna(), C_WHITE, n);
    }
    api_label(fb, ox, oy, 16, 48, "reserved");
    api_label(fb, ox, oy, 106, 58, "pressed");
    api_label(fb, ox, oy, 166, 48, "modifiers");
    api_label(fb, ox, oy, 16, 78, "modifiers: 1 Shift 2 Ctrl");
    api_label(fb, ox, oy, 16, 94, "4 Alt 8 Super; 0xFF = idle");
}

const ApiFunc api_fc_parser_feed = {
    "fc_parser_feed", 0, "Reading events",
    "bool fc_parser_feed(FcParser *p, uint8_t byte, FcEvent *out);",
    { "SPI is full duplex: for every byte sent the card sends one back,",
      "its events back to back, 0xFF when it has none (send 0xFF to just",
      "read). Feed every byte; true when an event is complete." },
    { { "p", "set up once with fc_parser_init(&p)" }, { "byte", "one byte from the card" },
      { "out", "the event: type, pressed, modifiers, window, part, its fields" } },
    parser_example, true, true, nullptr,
};

// ---- Keyboard ------------------------------------------------------------------

static void keyboard_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = 0;
    api_put_event_start(ex, EVENT_KEYBOARD, true, 0x01);   // Shift
    api_put16(ex, 0);                                // window 0: the screen
    api_put8(ex, 0x04);                              // HID: A
    api_put8(ex, 'A');
    snprintf(ex->call, sizeof ex->call, "Shift+A pressed");
    api_field(ex, "keyboard", 1);
    api_field(ex, "pressed, Shift", 1);
    api_field(ex, "window", 2);
    api_field(ex, "HID key", 1);
    api_field(ex, "char, UTF-8", 1);
    static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
    if (!api_parse_event(ex, &ev))
        return;
    char l[4][48];
    snprintf(l[0], sizeof l[0], "type = FC_EV_KEYBOARD (%d)", ev.type);
    snprintf(l[1], sizeof l[1], "pressed = %s, modifiers = %d", bool_text(ev.pressed),
             ev.modifiers);
    snprintf(l[2], sizeof l[2], "window = %d, key.hid = 0x%02X", ev.window, ev.key.hid);
    snprintf(l[3], sizeof l[3], "key.ch = '%c' (U+%04X)", (char)ev.key.ch, (unsigned)ev.key.ch);
    const char *lines[] = { "fc_parser_feed gives:", l[0], l[1], l[2], l[3] };
    api_show_lines(fb, ox, oy, lines, 5);
}

const ApiFunc api_ev_keyboard = {
    "Keyboard", 0, "event type 0",
    "typedef struct { uint8_t hid; uint32_t ch; } FcKey;   // ev.key",
    { "A key pressed or released on the card's USB keyboard. 6 to 9",
      "bytes: the character is UTF-8 in the card's layout, one 0 byte",
      "for keys without one (arrows, F1...). Window 0 = the screen." },
    { { "hid", "USB HID key code (modifier keys 0xE0-0xE7)" },
      { "ch", "Unicode character, 0 = none" } },
    keyboard_example, true, true, nullptr,
};

// ---- Mouse button --------------------------------------------------------------

static void button_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = 0;
    api_put_event_start(ex, EVENT_MOUSE_BUTTON, true, 0);
    api_put16(ex, 0);
    api_put8(ex, FC_PART_CLIENT);
    api_put8(ex, FC_BUTTON_LEFT);
    api_put16(ex, 320);
    api_put16(ex, 240);
    ex->bytes[1] |= 0x20;   // the second press of a double click
    snprintf(ex->call, sizeof ex->call, "left button pressed at (320, 240): a double click");
    api_field(ex, "button", 1);
    api_field(ex, "flags", 1);
    api_field(ex, "window", 2);
    api_field(ex, "part", 1);
    api_field(ex, "button", 1);
    api_field(ex, "x", 2);
    api_field(ex, "y", 2);
    static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
    if (!api_parse_event(ex, &ev))
        return;
    char l[4][48];
    snprintf(l[0], sizeof l[0], "type = FC_EV_MOUSE_BUTTON (%d)", ev.type);
    snprintf(l[1], sizeof l[1], "pressed = %s, window %d, part %d", bool_text(ev.pressed),
             ev.window, ev.part);
    snprintf(l[2], sizeof l[2], "button %d, x %d, y %d", ev.mouse_button.button,
             ev.mouse_button.x, ev.mouse_button.y);
    snprintf(l[3], sizeof l[3], "double_click = %s", bool_text(ev.mouse_button.double_click));
    const char *lines[] = { "fc_parser_feed gives:", l[0], l[1], l[2], l[3] };
    api_show_lines(fb, ox, oy, lines, 5);
}

const ApiFunc api_ev_mouse_button = {
    "Mouse button", 0, "event type 1",
    "typedef struct { uint8_t button; bool double_click; int16_t x, y; } FcMouseButton;",
    { "A mouse button pressed or released, with where the pointer was.",
      "Always sent in graphics mode. The wheel comes as presses of",
      "buttons 3 (up) and 4 (down), one per notch, with no release." },
    { { "button", "0 left, 1 right, 2 middle, 3 wheel up, 4 wheel down" },
      { "double_click", "flags bit 5: a second press within 400 ms and 4 px" },
      { "x, y", "pointer position, in pixels (window 0, client: the screen)" } },
    button_example, true, true, nullptr,
};

// ---- Mouse motion --------------------------------------------------------------

static void motion_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = 0;
    api_put_event_start(ex, EVENT_MOUSE_MOTION, false, 0);
    api_put16(ex, 0);
    api_put8(ex, FC_PART_CLIENT);
    api_put16(ex, 330);
    api_put16(ex, 236);
    api_put16(ex, 10);
    api_put16(ex, (uint16_t)-4);
    api_put8(ex, 1 << FC_BUTTON_LEFT);
    snprintf(ex->call, sizeof ex->call, "moved 10 right, 4 up, left button held");
    api_field(ex, "motion", 1);
    api_field(ex, "flags", 1);
    api_field(ex, "window", 2);
    api_field(ex, "part", 1);
    api_field(ex, "x", 2);
    api_field(ex, "y", 2);
    api_field(ex, "dx", 2);
    api_field(ex, "dy", 2);
    api_field(ex, "buttons", 1);
    static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
    if (!api_parse_event(ex, &ev))
        return;
    char l[3][48];
    snprintf(l[0], sizeof l[0], "type = FC_EV_MOUSE_MOTION (%d)", ev.type);
    snprintf(l[1], sizeof l[1], "x %d, y %d, dx %d, dy %d", ev.mouse_motion.x,
             ev.mouse_motion.y, ev.mouse_motion.dx, ev.mouse_motion.dy);
    snprintf(l[2], sizeof l[2], "buttons = 0x%02X (left held)", ev.mouse_motion.buttons);
    const char *lines[] = { "fc_parser_feed gives:", l[0], l[1], l[2] };
    api_show_lines(fb, ox, oy, lines, 4);
}

const ApiFunc api_ev_mouse_motion = {
    "Mouse motion", 0, "event type 2",
    "typedef struct { int16_t x, y, dx, dy; uint8_t buttons; } FcMouseMotion;",
    { "Every mouse move, once turned on with fc_motion_events (off at",
      "start). dx and dy are the mouse's own movement, also at the",
      "screen edge where the pointer stops." },
    { { "x, y", "pointer position after the move" }, { "dx, dy", "movement, signed" },
      { "buttons", "held now, bit n = button n" } },
    motion_example, true, true, nullptr,
};

// ---- Info answer ---------------------------------------------------------------

static void info_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    ex->len = 0;
    api_put_event_start(ex, EVENT_INFO, false, 0);
    api_put8(ex, FC_PROTOCOL_VERSION);
    api_put8(ex, 0x10);            // single buffer, 640x480
    api_put32(ex, 532480);         // total memory
    api_put32(ex, 346112);         // available
    api_put32(ex, 346112);         // largest block
    api_put16(ex, 0x0707);         // all resolutions, single and double
    api_put8(ex, 0x03 | 2 << 2 | 1 << 5);   // keyboard, mouse, emulator, window buffers
    api_put16(ex, 1200);
    api_put8(ex, 0);               // no GUI mode
    snprintf(ex->call, sizeof ex->call, "the answer to fc_info");
    api_field(ex, "info", 1);
    api_field(ex, "flags", 1);
    api_field(ex, "version", 1);
    api_field(ex, "mode|res", 1);
    api_field(ex, "total memory", 4);
    api_field(ex, "available", 4);
    api_field(ex, "largest block", 4);
    api_field(ex, "resolutions", 2);
    api_field(ex, "devices", 1);
    api_field(ex, "SPI kHz", 2);
    api_field(ex, "windows", 1);
    static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
    if (!api_parse_event(ex, &ev))
        return;
    char l[5][48];
    snprintf(l[0], sizeof l[0], "version %d, mode %d, res %d", ev.info.protocol_version,
             ev.info.mode, ev.info.resolution);
    snprintf(l[1], sizeof l[1], "memory %u / %u / %u", (unsigned)ev.info.total_memory,
             (unsigned)ev.info.available_memory, (unsigned)ev.info.largest_free_block);
    snprintf(l[2], sizeof l[2], "resolutions 0x%X / 0x%X", ev.info.resolutions_single,
             ev.info.resolutions_double);
    snprintf(l[3], sizeof l[3], "keyboard %s, mouse %s", bool_text(ev.info.keyboard_connected),
             bool_text(ev.info.mouse_connected));
    snprintf(l[4], sizeof l[4], "output %d, SPI %d kHz, windows %d", ev.info.output_type,
             ev.info.max_spi_clock_khz, ev.info.max_windows);
    const char *lines[] = { "ev.info:", l[0], l[1], l[2], l[3], l[4] };
    api_show_lines(fb, ox, oy, lines, 6);
}

const ApiFunc api_ev_info = {
    "Info answer", 0, "event type 3",
    "FcInfo info;   // ev.info: version, mode, memory, resolutions, devices, SPI, windows",
    { "The answer to fc_info, 22 bytes. Resolutions: bit n = resolution n",
      "of fc_mode_switch (3-5 only on a 16:9 monitor), single buffer then",
      "double. Devices: bit 0 keyboard, 1 mouse, 2-4 output (0 VGA, 1 DVI,",
      "2 emulator), 5 windows can be double-buffered (fc_double_buffer)." },
    { { "memory", "total, available, largest free block (bytes)" },
      { "max_spi_clock", "fastest SPI clock the card keeps up with, kHz" },
      { "max_windows", "GUI mode's windows, root included; 0 = no GUI mode" } },
    info_example, true, true, nullptr,
};

// ---- Echo ----------------------------------------------------------------------

static void echo_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = 0;
    api_put_event_start(ex, EVENT_ECHO, false, 0);
    api_put8(ex, 0x5A);
    snprintf(ex->call, sizeof ex->call, "the answer to fc_echo(buf, max, 0x5A)");
    api_field(ex, "echo", 1);
    api_field(ex, "flags", 1);
    api_field(ex, "byte", 1);
}

const ApiFunc api_ev_echo = {
    "Echo answer", 0, "event type 4",
    "uint8_t echo;   // ev.echo",
    { "The answer to fc_echo (0xF3): the byte it carried, back, after",
      "the events queued before it, so a host can check the stream is",
      "in sync." },
    { { "echo", "the byte sent with 0xF3" } },
    echo_example, false, true, nullptr,
};

// ---- Frame shown -------------------------------------------------------------------

static void frame_shown_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    (void)fb, (void)ox, (void)oy;
    ex->len = 0;
    api_put_event_start(ex, EVENT_FRAME_SHOWN, false, 0);
    api_put16(ex, 2);        // window
    api_put16(ex, 0x1234);   // VSync count
    snprintf(ex->call, sizeof ex->call, "after fc_swap_window(buf, max, 2)");
    api_field(ex, "frame", 1);
    api_field(ex, "flags", 1);
    api_field(ex, "window", 2);
    api_field(ex, "VSync", 2);
}

const ApiFunc api_ev_frame_shown = {
    "Frame shown", 0, "event type 11",
    "typedef struct { uint16_t vsync; } FcFrameShown;   // ev.frame_shown",
    { "A swap of ev.window (0 in graphics mode) went on screen at this",
      "VSync, with fc_frame_events on. One apart from the last: no VSync",
      "missed; two: the frame came a VSync late." },
    { { "window", "fc_swap_window's; 0 for fc_swap" },
      { "vsync", "the card's VSync count, low 16 bits" } },
    frame_shown_example, false, true, nullptr,
};

// ---- Screenshot chunk ----------------------------------------------------------

static void screenshot_example(ApiExample *ex, Framebuffer *fb, int ox, int oy)
{
    // A 16x2 capture in one chunk: the FVB header, then three RLE runs.
    static const uint8_t file[] = { 'F', 'B', 1, 16, 0, 2, 0, 255, 1, 0xF1, 0x74, 0x71 };
    ex->len = 0;
    api_put_event_start(ex, EVENT_SCREENSHOT, false, 0);
    ex->bytes[1] = 0x40;   // last chunk
    api_put8(ex, sizeof file);
    for (size_t i = 0; i < sizeof file; i++)
        api_put8(ex, file[i]);
    snprintf(ex->call, sizeof ex->call, "an answer to fc_screenshot_next");
    api_field(ex, "shot", 1);
    api_field(ex, "flags", 1);
    api_field(ex, "length", 1);
    api_field(ex, "FVB header", 9);
    api_field(ex, "runs", 3);
    static FcEvent ev;   // static: about 250 bytes, and core 0 has a 4 KB stack
    if (!api_parse_event(ex, &ev))
        return;
    char l[2][48];
    snprintf(l[0], sizeof l[0], "last %s, length %d", bool_text(ev.screenshot.last),
             ev.screenshot.length);
    snprintf(l[1], sizeof l[1], "data: \"FB\", 16x2, RLE, 3 runs");
    const char *lines[] = { "ev.screenshot:", l[0], l[1] };
    api_show_lines(fb, ox, oy, lines, 3);
}

const ApiFunc api_ev_screenshot = {
    "Screenshot chunk", 0, "event type 10",
    "FcScreenshotChunk screenshot;   // ev.screenshot: last, length, data[240]",
    { "The answer to fc_screenshot_next: the next piece of the FVB file,",
      "up to 240 bytes, header first. Flags bit 6: the last chunk. Write",
      "the pieces out in order; an empty last chunk: no capture running.",
      "fvb-convert --to-png turns the file into a PNG." },
    { { "last", "the file is complete" }, { "length", "bytes in data, 0-240" } },
    screenshot_example, true, true, nullptr,
};
