// Configuration and storage (tasks 4.1-4.4): the saved settings' format,
// backward compatibility, defaults on damage, and writes only on a change.
// The terminal's first start (the load) is tested first: it happens once
// per program.
#include "check.h"

#include "comm/comm.h"
#include "comm_test.h"
#include "config/config.h"
#include "config/config_storage.h"
#include "config_storage_test.h"
#include "input/input.h"
#include "output/output.h"
#include "terminal/terminal.h"

#include <string.h>

enum {
    HEADER = 8,          // "FCFG", version, payload size
    V1_PAYLOAD = 15,     // font .. layout
    V2_PAYLOAD = 17,     // + inset rows, inset columns
    V3_PAYLOAD = 18,     // + aspect ratio
    V3_SIZE = HEADER + V3_PAYLOAD + 4,
    OFS_VERSION = 4,
    OFS_PAYLOAD_SIZE = 6,
    OFS_FONT = HEADER + 0,
    OFS_RESOLUTION = HEADER + 1,
    OFS_BAUD = HEADER + 2,
    OFS_FG = HEADER + 11,
    OFS_BG = HEADER + 12,
    OFS_LAYOUT = HEADER + 14,
    OFS_INSET_ROWS = HEADER + 15,
    OFS_INSET_COLS = HEADER + 16,
    OFS_ASPECT = HEADER + 17,
};

enum { KEY_ESCAPE = 0x29, KEY_F12 = 0x45, KEY_RIGHT = 0x4F, KEY_LEFT = 0x50, KEY_DOWN = 0x51 };

static Framebuffer card;

// Same CRC-32 as config.c (zlib's), written out again so the test checks
// the format rather than trusting the code under test.
static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++)
            crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
    }
    return ~crc;
}

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

// Fixes the payload size and checksum of a blob whose payload is n bytes.
static size_t seal(uint8_t *blob, size_t n)
{
    put16(blob + OFS_PAYLOAD_SIZE, (uint16_t)n);
    uint32_t crc = crc32(blob, HEADER + n);
    for (int i = 0; i < 4; i++)
        blob[HEADER + n + (size_t)i] = (uint8_t)(crc >> (8 * i));
    return HEADER + n + 4;
}

// The blob config_save writes for s.
static size_t blob_of(const TerminalSettings *s, uint8_t *out)
{
    config_storage_test_set(CONFIG_AREA_SETTINGS, nullptr, 0);
    TerminalSettings none = terminal_default_settings;
    config_load(&none);              // nothing stored: compares against the defaults
    TerminalSettings other = *s;
    other.fg ^= 1;                   // something different from s, so s gets written
    config_save(&other);
    config_save(s);
    size_t size;
    const uint8_t *blob = config_storage_test_blob(CONFIG_AREA_SETTINGS, &size);
    memcpy(out, blob, size);
    return size;
}

static bool same(const TerminalSettings *a, const TerminalSettings *b)
{
    return a->font == b->font && a->resolution == b->resolution && a->baud == b->baud
           && a->cursor == b->cursor && a->cursor_blink == b->cursor_blink && a->bold == b->bold
           && a->italic == b->italic && a->bell == b->bell && a->fg == b->fg && a->bg == b->bg
           && a->gray == b->gray && a->layout == b->layout && a->inset_rows == b->inset_rows
           && a->inset_cols == b->inset_cols && a->aspect == b->aspect;
}

static TerminalSettings changed_settings(void)
{
    TerminalSettings s = terminal_default_settings;
    s.font = 1;
    s.resolution = FB_RES_640X240;
    s.baud = 9600;
    s.cursor = TERMINAL_CURSOR_BAR;
    s.cursor_blink = false;
    s.bold = TERMINAL_BOLD_BRIGHT;
    s.italic = TERMINAL_ITALIC_HALVES;
    s.bell = TERMINAL_BELL_AUDIBLE;
    s.fg = 10;
    s.bg = 4;
    s.gray = 3;
    s.layout = 2;
    s.inset_rows = 3;
    s.inset_cols = 7;
    s.aspect = OUTPUT_ASPECT_16_9;
    return s;
}

static void start_terminal(void)
{
    fb_free(&card);
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(input_start(&card));
    CHECK(comm_init(&card));
    CHECK(comm_start_terminal());
}

// ---- the terminal reads the settings at its first start --------------------------

static void test_terminal_loads_at_first_start(void)
{
    uint8_t blob[CONFIG_STORAGE_MAX];
    TerminalSettings s = terminal_default_settings;
    s.fg = 10;
    s.bg = 4;
    s.layout = 2;
    s.baud = 9600;
    size_t size = blob_of(&s, blob);
    config_storage_test_set(CONFIG_AREA_SETTINGS, blob, size);

    start_terminal();
    const TerminalSettings *now = terminal_settings();
    CHECK(now->fg == 10 && now->bg == 4 && now->layout == 2 && now->baud == 9600);
    CHECK(comm_test_uart_baud() == 9600);   // the UART follows
    CHECK(fb_get_pixel(&card, 0, 0) == 4);  // cleared to the saved background

    // Only the first start reads them.
    TerminalSettings d = terminal_default_settings;
    terminal_set_settings(&d);
    start_terminal();
    CHECK(terminal_settings()->fg == terminal_default_settings.fg);
}

// ---- format (4.1) ----------------------------------------------------------------

static void test_format(void)
{
    uint8_t blob[CONFIG_STORAGE_MAX];
    TerminalSettings s = changed_settings();
    size_t size = blob_of(&s, blob);
    CHECK(size == V3_SIZE);
    CHECK(memcmp(blob, "FCFG", 4) == 0);
    CHECK(blob[OFS_VERSION] == 3 && blob[OFS_VERSION + 1] == 0);
    CHECK(blob[OFS_PAYLOAD_SIZE] == V3_PAYLOAD && blob[OFS_PAYLOAD_SIZE + 1] == 0);
    CHECK(blob[OFS_FONT] == 1 && blob[OFS_RESOLUTION] == FB_RES_640X240);
    CHECK(blob[OFS_BAUD] == 0x80 && blob[OFS_BAUD + 1] == 0x25 && blob[OFS_BAUD + 2] == 0
          && blob[OFS_BAUD + 3] == 0);   // 9600, little-endian
    CHECK(blob[OFS_FG] == 10 && blob[OFS_BG] == 4 && blob[OFS_LAYOUT] == 2);
    CHECK(blob[OFS_INSET_ROWS] == 3 && blob[OFS_INSET_COLS] == 7);
    CHECK(blob[OFS_ASPECT] == OUTPUT_ASPECT_16_9);
    uint32_t crc = crc32(blob, HEADER + V3_PAYLOAD);
    CHECK(blob[V3_SIZE - 4] == (uint8_t)crc && blob[V3_SIZE - 1] == (uint8_t)(crc >> 24));
}

static void test_round_trip(void)
{
    uint8_t blob[CONFIG_STORAGE_MAX];
    TerminalSettings s = changed_settings();
    config_storage_test_set(CONFIG_AREA_SETTINGS, blob, blob_of(&s, blob));
    TerminalSettings loaded = terminal_default_settings;
    CHECK(config_load(&loaded));
    CHECK(same(&loaded, &s));
}

// ---- backward compatibility and damage (4.2) ---------------------------------------

static void test_nothing_stored(void)
{
    config_storage_test_set(CONFIG_AREA_SETTINGS, nullptr, 0);
    TerminalSettings s = changed_settings();
    CHECK(!config_load(&s));
    TerminalSettings expected = changed_settings();
    CHECK(same(&s, &expected));   // what was passed in stays
}

// An older version: only the fields it had are read, the rest keep the defaults.
static void test_older_version(void)
{
    uint8_t blob[CONFIG_STORAGE_MAX];
    TerminalSettings s = changed_settings();
    blob_of(&s, blob);
    size_t size = seal(blob, 6);   // font, resolution, baud only
    config_storage_test_set(CONFIG_AREA_SETTINGS, blob, size);
    TerminalSettings loaded = terminal_default_settings;
    CHECK(config_load(&loaded));
    CHECK(loaded.font == 1 && loaded.resolution == FB_RES_640X240 && loaded.baud == 9600);
    CHECK(loaded.cursor == terminal_default_settings.cursor);
    CHECK(loaded.fg == terminal_default_settings.fg && loaded.layout == 0);

    // Version 1 (before the insets): no insets.
    blob_of(&s, blob);
    blob[OFS_VERSION] = 1;
    size = seal(blob, V1_PAYLOAD);
    config_storage_test_set(CONFIG_AREA_SETTINGS, blob, size);
    loaded = terminal_default_settings;
    CHECK(config_load(&loaded));
    CHECK(loaded.layout == 2 && loaded.inset_rows == 0 && loaded.inset_cols == 0);

    // Version 2 (before the aspect ratio): a 4:3 monitor.
    blob_of(&s, blob);
    blob[OFS_VERSION] = 2;
    size = seal(blob, V2_PAYLOAD);
    config_storage_test_set(CONFIG_AREA_SETTINGS, blob, size);
    loaded = terminal_default_settings;
    CHECK(config_load(&loaded));
    CHECK(loaded.inset_cols == 7 && loaded.aspect == OUTPUT_ASPECT_4_3);

    // A field cut in the middle is not read.
    size = seal(blob, 4);
    config_storage_test_set(CONFIG_AREA_SETTINGS, blob, size);
    loaded = terminal_default_settings;
    CHECK(config_load(&loaded));
    CHECK(loaded.font == 1 && loaded.baud == terminal_default_settings.baud);
}

// A newer version (more fields): the known ones are read, the rest skipped.
static void test_newer_version(void)
{
    uint8_t blob[CONFIG_STORAGE_MAX];
    TerminalSettings s = changed_settings();
    blob_of(&s, blob);
    blob[OFS_VERSION] = 4;
    blob[HEADER + V3_PAYLOAD] = 0xAB;   // a field this firmware doesn't know
    blob[HEADER + V3_PAYLOAD + 1] = 0xCD;
    size_t size = seal(blob, V3_PAYLOAD + 2);
    config_storage_test_set(CONFIG_AREA_SETTINGS, blob, size);
    TerminalSettings loaded = terminal_default_settings;
    CHECK(config_load(&loaded));
    CHECK(same(&loaded, &s));

    // Saved unchanged: the newer fields stay in storage.
    int writes = config_storage_test_writes();
    CHECK(config_save(&loaded));
    CHECK(config_storage_test_writes() == writes);
}

static void check_defaults_from(const uint8_t *blob, size_t size)
{
    config_storage_test_set(CONFIG_AREA_SETTINGS, blob, size);
    TerminalSettings loaded = terminal_default_settings;
    CHECK(!config_load(&loaded));
    CHECK(same(&loaded, &terminal_default_settings));
}

static void test_damaged(void)
{
    uint8_t good[CONFIG_STORAGE_MAX], blob[CONFIG_STORAGE_MAX];
    TerminalSettings s = changed_settings();
    size_t size = blob_of(&s, good);

    memcpy(blob, good, size);
    blob[OFS_FG] ^= 0x01;              // a flipped bit: checksum fails
    check_defaults_from(blob, size);

    memcpy(blob, good, size);
    blob[size - 1] ^= 0x80;            // the checksum itself
    check_defaults_from(blob, size);

    check_defaults_from(good, size - 1);   // write cut short
    check_defaults_from(good, 5);          // header cut short

    memcpy(blob, good, size);
    blob[0] = 'X';                     // not a settings blob
    check_defaults_from(blob, size);

    memset(blob, 0xFF, sizeof blob);   // erased flash
    check_defaults_from(blob, size);
}

// ---- writes only when something changed (4.4) --------------------------------------

static void test_save_only_changes(void)
{
    config_storage_test_set(CONFIG_AREA_SETTINGS, nullptr, 0);
    TerminalSettings s = terminal_default_settings;
    config_load(&s);
    int writes = config_storage_test_writes();
    CHECK(config_save(&s));                  // the defaults, nothing stored: no write
    CHECK(config_storage_test_writes() == writes);

    s.fg = 3;
    CHECK(config_save(&s));
    CHECK(config_storage_test_writes() == writes + 1);
    CHECK(config_save(&s));                  // same again
    CHECK(config_storage_test_writes() == writes + 1);

    s.fg = 15;                               // back to the defaults: a change from what's stored
    CHECK(config_save(&s));
    CHECK(config_storage_test_writes() == writes + 2);

    // Loaded settings saved unchanged: no write.
    s.bg = 2;
    config_save(&s);
    TerminalSettings loaded = terminal_default_settings;
    CHECK(config_load(&loaded));
    writes = config_storage_test_writes();
    CHECK(config_save(&loaded));
    CHECK(config_storage_test_writes() == writes);
}

static void key(uint8_t hid, uint8_t modifiers)
{
    InputEvent ev = { .type = INPUT_KEY, .hid = hid, .pressed = true, .modifiers = modifiers };
    terminal_input(&ev);
    ev.pressed = false;
    terminal_input(&ev);
}

// The setup menu saves when it closes, and only when a value changed.
static void test_menu_saves_on_close(void)
{
    terminal_set_settings(&terminal_default_settings);
    config_storage_test_set(CONFIG_AREA_SETTINGS, nullptr, 0);
    TerminalSettings d = terminal_default_settings;
    config_load(&d);
    start_terminal();
    int writes = config_storage_test_writes();

    key(KEY_F12, INPUT_MOD_CTRL);           // open, close: nothing changed
    key(KEY_ESCAPE, 0);
    CHECK(config_storage_test_writes() == writes);

    key(KEY_F12, INPUT_MOD_CTRL);           // the text color: one step right
    for (int i = 0; i < 10; i++)            // font .. bell, then text
        key(KEY_DOWN, 0);
    key(KEY_RIGHT, 0);
    CHECK(config_storage_test_writes() == writes);   // not while the menu is open
    uint8_t fg = terminal_settings()->fg;
    CHECK(fg != terminal_default_settings.fg);
    key(KEY_ESCAPE, 0);
    CHECK(config_storage_test_writes() == writes + 1);

    TerminalSettings loaded = terminal_default_settings;
    CHECK(config_load(&loaded));
    CHECK(loaded.fg == fg);

    key(KEY_F12, INPUT_MOD_CTRL);           // a value changed and changed back
    for (int i = 0; i < 9; i++)
        key(KEY_DOWN, 0);
    key(KEY_RIGHT, 0);
    key(KEY_LEFT, 0);
    key(KEY_ESCAPE, 0);
    CHECK(config_storage_test_writes() == writes + 1);
}

int main(void)
{
    test_terminal_loads_at_first_start();
    test_format();
    test_round_trip();
    test_nothing_stored();
    test_older_version();
    test_newer_version();
    test_damaged();
    test_save_only_changes();
    test_menu_saves_on_close();
    return check_exit_code();
}
