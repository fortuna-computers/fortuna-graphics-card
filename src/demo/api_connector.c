// API reference, hardware: the card's two connectors (schematic
// fortuna-vga.kicad_sch): J3, the 10-pin host connector (SPI), and J5,
// the 6-pin UART header (terminal). Both drawn as in the schematic, and a
// table of their signals: direction seen from the card, meaning.
#include "api_funcs.h"
#include "gfx.h"

#include <stdio.h>

enum {
    PIN_ROWS = 5,
    PIN_STEP = 28,
    PIN_SIZE = 22,
    PIN_TOP = 96,
    BODY_X = 84,
    LEFT_PIN_X = 92,
    RIGHT_PIN_X = 124,
    UART_X = 44,
    UART_Y = 274,
    UART_STEP = 28,
    TABLE_X = 240,
    TABLE_Y = 80,
    ROW_H = 18,
    LEGEND_Y = 342,
    NOTES_Y = 362,
};

typedef enum { G_SPI, G_PINS, G_UART, G_POWER, G_NONE } Group;

static const struct {
    uint8_t fill, text;
    const char *name;
} groups[] = {
    [G_SPI] = { C_GREEN, C_LIME, "SPI" },
    [G_PINS] = { C_DARK_ORANGE, C_ORANGE, "host pins" },
    [G_UART] = { C_BLUE, C_SKY, "UART" },
    [G_POWER] = { C_RED, C_PINK, "power" },
    [G_NONE] = { C_NAVY, C_BLUE, "not connected" },
};

// A connector pin. Directions are the card's: "in" = the host drives it.
typedef struct {
    const char *name;
    Group group;
    const char *dir;
    const char *meaning;
} Pin;

// J3, pin by number (index + 1).
static const Pin pins[10] = {
    { "+5V", G_POWER, "", "supply, shared with J5 and USB" },
    { "MOSI", G_SPI, "in", "SPI data, host to card" },
    { "MISO", G_SPI, "out", "SPI data, card to host: events" },
    { "SCK", G_SPI, "in", "SPI clock, mode 3" },
    { "GND", G_POWER, "", "ground" },
    { "RESYNC", G_PINS, "in", "falling edge: drop a cut command" },
    { "BUSY", G_PINS, "out", "high: queue nearly full, wait" },
    { "INT", G_PINS, "out", "low while events are pending" },
    { "VSYNC", G_PINS, "out", "VGA vertical sync: frame done" },
    { "CS", G_SPI, "in", "SPI chip select, active low" },
};

// J5, pin by number: the 6-pin FTDI cable layout, with the cable's GND
// (black) wire on pin 6.
static const Pin uart_pins[6] = {
    { "", G_NONE, "", "" },
    { "TX", G_UART, "out", "UART, card to host (terminal)" },
    { "RX", G_UART, "in", "UART, host to card (terminal)" },
    { "+5V", G_POWER, "", "" },
    { "", G_NONE, "", "" },
    { "GND", G_POWER, "", "" },
};

static const char *const notes[] = {
    "3.3 V logic. SPI mode 3 (clock idles high, data sampled on the rising edge), up to",
    "the clock the info query reports. MISO sends 0xFF while no event is waiting.",
    "BUSY and INT have 10 kOhm pull-ups to 3.3 V: a booting card reads busy, no events.",
    "RESYNC is pulled up by the card. VSYNC is the VGA signal itself, through 100 Ohm.",
    "J5 takes a 6-pin FTDI cable (black GND wire on pin 6) for the terminal.",
};

const ApiFunc api_hw_connector = {
    .name = "Connectors",
    .command = "J3 host connector, J5 UART header",
    .explain = { "Where the host plugs in: J3 for SPI commands and events, the pins that",
                 "pace them, and power; J5 for the UART terminal. Pin by pin." },
    .draw_page = api_connector_draw,
};

static void pin(Framebuffer *fb, int x, int y, int n, Group group)
{
    const Font *small = gfx_fortuna();
    fb_fill_rect(fb, (int16_t)x, (int16_t)y, PIN_SIZE, PIN_SIZE, groups[group].fill);
    char num[4];
    snprintf(num, sizeof num, "%d", n);
    gfx_text(fb, x + (PIN_SIZE - gfx_text_width(small, num)) / 2, y + 4, small, C_WHITE, num);
}

// The pin box for J3's pin n (1-10): numbered like a DIP chip, 1-5 down
// the left (the notch side), 6-10 back up the right.
static void pin_box(int n, int *x, int *y)
{
    bool left = n <= PIN_ROWS;
    *x = left ? LEFT_PIN_X : RIGHT_PIN_X;
    *y = PIN_TOP + (left ? n - 1 : 2 * PIN_ROWS - n) * PIN_STEP;
}

static void draw_host_connector(Framebuffer *fb)
{
    const Font *ibm = gfx_ibm();
    int body_y = PIN_TOP - 6;
    int body_h = PIN_ROWS * PIN_STEP + 6;
    int body_w = RIGHT_PIN_X + PIN_SIZE + 8 - BODY_X;
    gfx_text(fb, 16, PIN_TOP - 24, gfx_fortuna(), C_YELLOW, "J3, host connector");
    fb_rect(fb, BODY_X, (int16_t)body_y, (uint16_t)body_w, (uint16_t)body_h, C_WHITE);
    // The notch: a gap in the left wall beside pin 3, the middle one.
    int notch_y = PIN_TOP + 2 * PIN_STEP + PIN_SIZE / 2 - 12;
    fb_line(fb, BODY_X, (int16_t)notch_y, BODY_X, (int16_t)(notch_y + 24), C_BLACK);
    fb_hline(fb, BODY_X, (int16_t)notch_y, 6, C_WHITE);
    fb_line(fb, BODY_X + 5, (int16_t)notch_y, BODY_X + 5, (int16_t)(notch_y + 24), C_WHITE);
    fb_hline(fb, BODY_X, (int16_t)(notch_y + 24), 6, C_WHITE);

    for (int n = 1; n <= 10; n++) {
        int x, y;
        pin_box(n, &x, &y);
        const typeof(groups[0]) *g = &groups[pins[n - 1].group];
        pin(fb, x, y, n, pins[n - 1].group);
        const char *name = pins[n - 1].name;
        int ty = y + (PIN_SIZE - ibm->height) / 2;
        if (n <= PIN_ROWS)
            gfx_text(fb, BODY_X - 6 - gfx_text_width(ibm, name), ty, ibm, g->text, name);
        else
            gfx_text(fb, BODY_X + body_w + 6, ty, ibm, g->text, name);
    }
}

// J5, a single row of six pins, 1 on the left.
static void draw_uart_header(Framebuffer *fb)
{
    const Font *small = gfx_fortuna();
    gfx_text(fb, 16, UART_Y - 22, small, C_YELLOW, "J5, UART header");
    int body_w = 5 * UART_STEP + PIN_SIZE + 8;
    fb_rect(fb, UART_X - 4, UART_Y - 4, (uint16_t)body_w, PIN_SIZE + 8, C_WHITE);
    for (int n = 1; n <= 6; n++) {
        int x = UART_X + (n - 1) * UART_STEP;
        const Pin *p = &uart_pins[n - 1];
        pin(fb, x, UART_Y, n, p->group);
        gfx_text(fb, x + (PIN_SIZE - gfx_text_width(small, p->name)) / 2,
                 UART_Y + PIN_SIZE + 6, small, groups[p->group].text, p->name);
    }
}

static void draw_legend(Framebuffer *fb)
{
    const Font *small = gfx_fortuna();
    int x = 16;
    for (int i = 0; i < (int)(sizeof groups / sizeof groups[0]); i++) {
        fb_fill_rect(fb, (int16_t)x, LEGEND_Y + 3, 8, 8, groups[i].fill);
        x = gfx_text(fb, x + 11, LEGEND_Y, small, groups[i].text, groups[i].name) + 10;
    }
}

typedef struct {
    int x;
    const char *head;
} Column;

static void table_row(Framebuffer *fb, int row, const Column *cols, const char *conn, int n,
                      const Pin *p)
{
    const Font *small = gfx_fortuna();
    int y = TABLE_Y + 24 + row * ROW_H;
    char num[8];
    snprintf(num, sizeof num, "%s.%d", conn, n);
    gfx_text(fb, TABLE_X + cols[0].x, y, small, C_WHITE, num);
    gfx_text(fb, TABLE_X + cols[1].x, y, small, groups[p->group].text, p->name);
    gfx_text(fb, TABLE_X + cols[2].x, y, small, C_WHITE, p->dir);
    gfx_text(fb, TABLE_X + cols[3].x, y, small, C_CYAN, p->meaning);
}

static void draw_table(Framebuffer *fb)
{
    const Font *small = gfx_fortuna();
    static const Column cols[] = { { 0, "Pin" }, { 44, "Name" }, { 100, "Dir" }, { 132, "Use" } };
    for (int c = 0; c < 4; c++)
        gfx_text(fb, TABLE_X + cols[c].x, TABLE_Y, gfx_ibm(), C_YELLOW, cols[c].head);
    fb_hline(fb, TABLE_X, TABLE_Y + 18, 640 - 16 - TABLE_X, C_BLUE);
    // All of J3, then J5's signal pins (its power pins are J3's too).
    int row = 0;
    for (int n = 1; n <= 10; n++)
        table_row(fb, row++, cols, "J3", n, &pins[n - 1]);
    for (int n = 1; n <= 6; n++)
        if (uart_pins[n - 1].group == G_UART)
            table_row(fb, row++, cols, "J5", n, &uart_pins[n - 1]);
    gfx_text(fb, TABLE_X, TABLE_Y + 24 + row * ROW_H + 4, small, C_BLUE,
             "Dir is the card's: in = the host drives it");
}

void api_connector_draw(Framebuffer *fb)
{
    fb_clear(fb, C_BLACK);
    gfx_page_title(fb, "CONNECTORS", "J3 host connector, J5 UART header", "Hardware");
    gfx_text(fb, 16, 48, gfx_fortuna(), C_CYAN,
             "J3: SPI for commands and events, and the pins that pace them. J5: the terminal.");
    draw_host_connector(fb);
    draw_uart_header(fb);
    draw_legend(fb);
    draw_table(fb);
    for (int i = 0; i < (int)(sizeof notes / sizeof notes[0]); i++)
        gfx_text(fb, 16, NOTES_Y + i * 15, gfx_fortuna(), C_WHITE, notes[i]);
}
