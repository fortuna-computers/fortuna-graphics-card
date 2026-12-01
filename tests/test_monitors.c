// The aspect ratio per monitor (task 14.5): the list in the monitors storage
// area (config.h), and the choice at power-on and when the setup menu closes
// (terminal/monitor.h), with the emulators' made-up monitor (FTN 0001, 4:3)
// answering or not. Auto from EDID (task 14.2) is in test_edid.c.
#include "check.h"

#include "comm/comm.h"

#include "config/config.h"
#include "config/config_storage.h"
#include "config_storage_test.h"
#include "output/emulator/edid_emulator.h"
#include "output/output.h"
#include "terminal/monitor.h"

#include <stdio.h>
#include <string.h>

static const MonitorId emulator_monitor = { "FTN", 1 };

static MonitorId monitor_n(int n)
{
    MonitorId m = { "ABC", (uint16_t)(0x100 + n) };
    return m;
}

static bool aspect_of(const MonitorId *m, OutputAspect *a)
{
    return config_monitor_aspect(m, a);
}

// First, before anything reads the list: a damaged one is ignored.
static void test_damaged_list(void)
{
    uint8_t junk[20];
    memset(junk, 0xA5, sizeof junk);
    config_storage_test_set(CONFIG_AREA_MONITORS, junk, sizeof junk);
    OutputAspect a;
    CHECK(!aspect_of(&emulator_monitor, &a));
    config_storage_test_set(CONFIG_AREA_MONITORS, nullptr, 0);
}

static void test_format(void)
{
    MonitorId vie = { "VIE", 0x1700 };
    CHECK(config_save_monitor_aspect(&vie, false, OUTPUT_ASPECT_16_9));
    size_t size;
    const uint8_t *blob = config_storage_test_blob(CONFIG_AREA_MONITORS, &size);
    static const uint8_t head[] = { 'F', 'M', 'O', 'N', 1, 0, 1, 'V', 'I', 'E', 0x00, 0x17, 1 };
    CHECK(size == sizeof head + 4);
    CHECK(memcmp(blob, head, sizeof head) == 0);
    size_t settings_size;
    config_storage_test_blob(CONFIG_AREA_SETTINGS, &settings_size);
    CHECK(settings_size == 0);   // the other area left alone
    CHECK(config_save_monitor_aspect(&vie, true, OUTPUT_ASPECT_4_3));   // Auto: removed
    OutputAspect a;
    CHECK(!aspect_of(&vie, &a));
}

static void test_list(void)
{
    OutputAspect a;
    for (int n = 0; n < CONFIG_MONITORS + 1; n++) {   // 13: the first drops out
        MonitorId m = monitor_n(n);
        CHECK(config_save_monitor_aspect(&m, false, n % 2 ? OUTPUT_ASPECT_16_9 : OUTPUT_ASPECT_4_3));
    }
    MonitorId first = monitor_n(0), second = monitor_n(1), last = monitor_n(CONFIG_MONITORS);
    CHECK(!aspect_of(&first, &a));
    CHECK(aspect_of(&second, &a) && a == OUTPUT_ASPECT_16_9);
    CHECK(aspect_of(&last, &a) && a == OUTPUT_ASPECT_4_3);
    size_t size;
    const uint8_t *blob = config_storage_test_blob(CONFIG_AREA_MONITORS, &size);
    CHECK(size == 7 + CONFIG_MONITORS * 6 + 4 && blob[6] == CONFIG_MONITORS);
    CHECK(blob[7 + 3] == (uint8_t)(0x100 + CONFIG_MONITORS));   // most recent first

    // Choosing again moves a monitor to the front, so it outlives newer ones.
    CHECK(config_save_monitor_aspect(&second, false, OUTPUT_ASPECT_4_3));
    MonitorId newer = monitor_n(50);
    CHECK(config_save_monitor_aspect(&newer, false, OUTPUT_ASPECT_16_9));
    MonitorId third = monitor_n(2);
    CHECK(aspect_of(&second, &a) && a == OUTPUT_ASPECT_4_3);
    CHECK(!aspect_of(&third, &a));   // the oldest now

    // Writes only on a change.
    int writes = config_storage_test_writes();
    CHECK(config_save_monitor_aspect(&newer, false, OUTPUT_ASPECT_16_9));   // first already
    MonitorId unknown = monitor_n(99);
    CHECK(config_save_monitor_aspect(&unknown, true, OUTPUT_ASPECT_4_3));   // Auto, not listed
    CHECK(config_storage_test_writes() == writes);
    CHECK(config_save_monitor_aspect(&newer, false, OUTPUT_ASPECT_4_3));
    CHECK(config_storage_test_writes() == writes + 1);
}

static void test_power_on(void)
{
    TerminalSettings s = terminal_default_settings;
    s.aspect = OUTPUT_ASPECT_16_9;   // the settings area's: for monitors without EDID
    s.aspect_auto = false;

    // Not listed: Auto, from its EDID (640x480: 4:3).
    TerminalSettings t = s;
    monitor_power_on_aspect(&t);
    CHECK(t.aspect_auto && t.aspect == OUTPUT_ASPECT_4_3);

    // Listed: its choice.
    CHECK(config_save_monitor_aspect(&emulator_monitor, false, OUTPUT_ASPECT_16_9));
    t = s;
    t.aspect = OUTPUT_ASPECT_4_3;
    monitor_power_on_aspect(&t);
    CHECK(!t.aspect_auto && t.aspect == OUTPUT_ASPECT_16_9);

    // No EDID: the settings area's.
    edid_emulator_set_answers(false);
    t = s;
    monitor_power_on_aspect(&t);
    CHECK(!t.aspect_auto && t.aspect == OUTPUT_ASPECT_16_9);
    CHECK(monitor_auto_aspect() == OUTPUT_ASPECT_4_3);
    edid_emulator_set_answers(true);
}

static void test_menu_choice(void)
{
    TerminalSettings s = terminal_default_settings;
    s.aspect = OUTPUT_ASPECT_4_3;   // for monitors without EDID
    s.aspect_auto = false;
    monitor_power_on_aspect(&s);    // the emulator's monitor, 16:9 saved above

    // 4:3 chosen for this monitor: saved for it, the settings area keeps its own.
    TerminalSettings chosen = s;
    chosen.aspect = OUTPUT_ASPECT_4_3;
    TerminalSettings stored = monitor_save_choice(&chosen);
    OutputAspect a;
    CHECK(aspect_of(&emulator_monitor, &a) && a == OUTPUT_ASPECT_4_3);
    CHECK(stored.aspect == OUTPUT_ASPECT_4_3 && !stored.aspect_auto);

    chosen.aspect = OUTPUT_ASPECT_16_9;
    stored = monitor_save_choice(&chosen);
    CHECK(aspect_of(&emulator_monitor, &a) && a == OUTPUT_ASPECT_16_9);
    CHECK(stored.aspect == OUTPUT_ASPECT_4_3);   // not the monitor's

    chosen.aspect_auto = true;                   // Auto: off the list
    chosen.aspect = monitor_auto_aspect();
    monitor_save_choice(&chosen);
    CHECK(!aspect_of(&emulator_monitor, &a));

    // Without EDID the choice goes to the settings area, as before.
    edid_emulator_set_answers(false);
    TerminalSettings none = terminal_default_settings;
    none.aspect = OUTPUT_ASPECT_4_3;
    none.aspect_auto = false;
    monitor_power_on_aspect(&none);
    none.aspect = OUTPUT_ASPECT_16_9;
    stored = monitor_save_choice(&none);
    CHECK(stored.aspect == OUTPUT_ASPECT_16_9);
    edid_emulator_set_answers(true);
}

int main(void)
{
    static Framebuffer card;   // a running card, as the terminal has it
    CHECK(fb_set_mode(&card, FB_RES_640X480, false));
    CHECK(output_start(&card));
    CHECK(comm_init(&card));
    test_damaged_list();
    test_format();
    test_list();
    test_power_on();
    test_menu_choice();
    return check_exit_code();
}
