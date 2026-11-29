// API reference, hardware: J3, the 12-pin host connector (schematic
// fortuna-vga.kicad_sch). The connector drawn as in the schematic, and a
// table of its pins: direction seen from the card, Pico 2 GPIO, meaning.
#include "api_funcs.h"
#include "gfx.h"

#include <stdio.h>

enum {
    PIN_ROWS = 6,
    PIN_STEP = 32,
    PIN_SIZE = 24,
    PIN_TOP = 104,
    BODY_X = 84,
    LEFT_PIN_X = 92,
    RIGHT_PIN_X = 128,
    TABLE_X = 240,
    TABLE_Y = 80,
    ROW_H = 18,
    NOTES_Y = 360,
};

typedef enum { G_SPI, G_PINS, G_UART, G_POWER } Group;

static const struct {
    uint8_t fill, text;
    const char *name;
} groups[] = {
    [G_SPI] = { C_GREEN, C_LIME, "SPI" },
    [G_PINS] = { C_DARK_ORANGE, C_ORANGE, "host pins" },
    [G_UART] = { C_BLUE, C_SKY, "UART" },
    [G_POWER] = { C_RED, C_PINK, "power" },
};

// Pin by number (index + 1). Directions are the card's: "in" = the host drives it.
static const struct {
    const char *name;
    Group group;
    const char *dir;
    const char *gpio;
    const char *meaning;
} pins[12] = {
    { "MOSI", G_SPI, "in", "GP4", "SPI data, host to card" },
    { "MISO", G_SPI, "out", "GP3", "SPI data, card to host: events" },
    { "SCK", G_SPI, "in", "GP2", "SPI clock, mode 3" },
    { "CS", G_SPI, "in", "GP5", "SPI chip select, active low" },
    { "INT", G_PINS, "out", "GP6", "low while events are pending" },
    { "BUSY", G_PINS, "out", "GP13", "high: queue nearly full, wait" },
    { "GND", G_POWER, "", "", "ground" },
    { "RESYNC", G_PINS, "in", "GP12", "falling edge: drop a cut command" },
    { "RX", G_UART, "in", "GP1", "UART, host to card (terminal)" },
    { "TX", G_UART, "out", "GP0", "UART, card to host (terminal)" },
    { "VSYNC", G_PINS, "out", "GP17", "VGA vertical sync: frame done" },
    { "+5V", G_POWER, "", "", "supply, shared with UART and USB" },
};

static const char *const notes[] = {
    "3.3 V logic. SPI mode 3 (clock idles high, data sampled on the rising edge), up to",
    "the clock the info query reports. MISO sends 0xFF while no event is waiting.",
    "BUSY and INT have 10 kOhm pull-ups to 3.3 V: a booting card reads busy, no events.",
    "RESYNC is pulled up by the card. VSYNC is the VGA signal itself, through 100 Ohm.",
    "For the terminal alone, the 6-pin FTDI header (J5) has TX, RX and power too.",
};

const ApiFunc api_hw_connector = {
    .name = "Connector",
    .command = "J3, the 12-pin host connector",
    .explain = { "Where the host plugs in: SPI for commands and events, the UART for the",
                 "terminal, the pins that pace them, and power. Pin by pin, with GPIOs." },
};

// The pin box for pin n (1-12): numbered like a DIP chip, 1-6 down the
// left (the notch side), 7-12 back up the right.
static void pin_box(int n, int *x, int *y)
{
    bool left = n <= PIN_ROWS;
    *x = left ? LEFT_PIN_X : RIGHT_PIN_X;
    *y = PIN_TOP + (left ? n - 1 : 2 * PIN_ROWS - n) * PIN_STEP;
}

static void draw_connector(Framebuffer *fb)
{
    const Font *small = gfx_fortuna();
    const Font *ibm = gfx_ibm();
    int body_y = PIN_TOP - 8;
    int body_h = PIN_ROWS * PIN_STEP + 8;
    int body_w = RIGHT_PIN_X + PIN_SIZE + 8 - BODY_X;
    fb_rect(fb, BODY_X, (int16_t)body_y, (uint16_t)body_w, (uint16_t)body_h, C_WHITE);
    // The notch: a gap in the left wall between pins 3 and 4.
    int notch_y = PIN_TOP + 3 * PIN_STEP - (PIN_STEP - PIN_SIZE) / 2 - 12;
    fb_line(fb, BODY_X, (int16_t)notch_y, BODY_X, (int16_t)(notch_y + 24), C_BLACK);
    fb_hline(fb, BODY_X, (int16_t)notch_y, 6, C_WHITE);
    fb_line(fb, BODY_X + 5, (int16_t)notch_y, BODY_X + 5, (int16_t)(notch_y + 24), C_WHITE);
    fb_hline(fb, BODY_X, (int16_t)(notch_y + 24), 6, C_WHITE);

    for (int n = 1; n <= 12; n++) {
        int x, y;
        pin_box(n, &x, &y);
        const typeof(groups[0]) *g = &groups[pins[n - 1].group];
        fb_fill_rect(fb, (int16_t)x, (int16_t)y, PIN_SIZE, PIN_SIZE, g->fill);
        char num[4];
        snprintf(num, sizeof num, "%d", n);
        gfx_text(fb, x + (PIN_SIZE - gfx_text_width(small, num)) / 2, y + 5, small, C_WHITE,
                 num);
        const char *name = pins[n - 1].name;
        int ty = y + (PIN_SIZE - ibm->height) / 2;
        if (n <= PIN_ROWS)
            gfx_text(fb, BODY_X - 6 - gfx_text_width(ibm, name), ty, ibm, g->text, name);
        else
            gfx_text(fb, BODY_X + body_w + 6, ty, ibm, g->text, name);
    }
    gfx_text(fb, 16, body_y + body_h + 8, small, C_SKY, "as in the schematic,");
    gfx_text(fb, 16, body_y + body_h + 22, small, C_SKY, "the notch on the 1-6 side");

    // Legend: the groups' colors.
    int x = 16, y = body_y + body_h + 42;
    for (int i = 0; i < (int)(sizeof groups / sizeof groups[0]); i++) {
        fb_fill_rect(fb, (int16_t)x, (int16_t)(y + 3), 8, 8, groups[i].fill);
        x = gfx_text(fb, x + 11, y, small, groups[i].text, groups[i].name) + 10;
    }
}

static void draw_table(Framebuffer *fb)
{
    const Font *small = gfx_fortuna();
    static const struct {
        int x;
        const char *head;
    } cols[] = { { 0, "Pin" }, { 34, "Name" }, { 88, "Dir" }, { 118, "GPIO" }, { 156, "Use" } };
    for (int c = 0; c < 5; c++)
        gfx_text(fb, TABLE_X + cols[c].x, TABLE_Y, gfx_ibm(), C_YELLOW, cols[c].head);
    fb_hline(fb, TABLE_X, TABLE_Y + 18, 640 - 16 - TABLE_X, C_BLUE);
    for (int n = 1; n <= 12; n++) {
        int y = TABLE_Y + 24 + (n - 1) * ROW_H;
        const typeof(pins[0]) *p = &pins[n - 1];
        char num[4];
        snprintf(num, sizeof num, "%2d", n);
        gfx_text(fb, TABLE_X + cols[0].x, y, small, C_WHITE, num);
        gfx_text(fb, TABLE_X + cols[1].x, y, small, groups[p->group].text, p->name);
        gfx_text(fb, TABLE_X + cols[2].x, y, small, C_WHITE, p->dir);
        gfx_text(fb, TABLE_X + cols[3].x, y, small, C_WHITE, p->gpio);
        gfx_text(fb, TABLE_X + cols[4].x, y, small, C_CYAN, p->meaning);
    }
    gfx_text(fb, TABLE_X, TABLE_Y + 24 + 12 * ROW_H + 4, small, C_BLUE,
             "Dir is the card's: in = the host drives it");
}

void api_connector_draw(Framebuffer *fb)
{
    fb_clear(fb, C_BLACK);
    gfx_page_title(fb, "CONNECTOR", "J3, the 12-pin host connector", "Hardware");
    gfx_text(fb, 16, 48, gfx_fortuna(), C_CYAN,
             "SPI for commands and events, the UART for the terminal, the pins that pace them.");
    draw_connector(fb);
    draw_table(fb);
    for (int i = 0; i < (int)(sizeof notes / sizeof notes[0]); i++)
        gfx_text(fb, 16, NOTES_Y + i * 15, gfx_fortuna(), C_WHITE, notes[i]);
}
