// Input on the Pico 2: TinyUSB in host mode on the native USB port, with a
// hub for keyboard and mouse. Ported from fortuna-vga's firmware/usb. Runs on
// core 1: tusb_rhport_init installs the USB interrupt on the core that calls it, and
// input_poll (tuh_task) runs the callbacks below there too.
//
// Mice are asked for the report protocol (most then send the wheel as well)
// and their reports are read with the boot layout: buttons, x, y, wheel,
// like fortuna-vga. A mouse whose reports start with a report ID would be
// misread (doc/OPEN_QUESTIONS.md). Keyboards are switched to the boot
// protocol (modifier byte + six key codes), and each report is compared with
// the previous one to find the keys that went down or up. The lock LEDs are
// sent whenever the input core's lock state differs from what the keyboard
// was last sent (input_poll; a control transfer can be refused while another
// is running, so it is simply tried again).
#include "input/input.h"
#include "input/input_core.h"

#include <stdio.h>
#include <string.h>
#include <tusb.h>

// TinyUSB 0.18 (the Pico SDK's bundled copy) stops polling a hub's status
// endpoint after enumerating the devices on it, so unplug/replug goes unseen.
// TinyUSB 0.21.0 panics ("buf_ctrl ... already available") when a device
// behind the hub misses an answer, as a low-speed mouse on the CH334 hub does;
// master after 0.21.0 fixes it (RX timeout handling in hcd_rp2040.c). Master
// still says 0.21.0, but only its Pico SDK targets set CFG_TUSB_OS to
// OPT_OS_PICO, which tells the two apart.
#if TUSB_VERSION_NUMBER < 2100 || CFG_TUSB_OS != OPT_OS_PICO
#error "TinyUSB master needed: cd ~/pico/pico-sdk/lib/tinyusb && git fetch origin && git checkout befe85e0e"
#endif

// Mounted mouse interfaces; more than one mouse may be plugged in.
static struct {
    bool used;
    uint8_t address;
    uint8_t instance;
} mice[CFG_TUH_HID];

static int find_mouse(uint8_t address, uint8_t instance)
{
    for (int i = 0; i < CFG_TUH_HID; i++)
        if (mice[i].used && mice[i].address == address && mice[i].instance == instance)
            return i;
    return -1;
}

static bool any_mouse(void)
{
    for (int i = 0; i < CFG_TUH_HID; i++)
        if (mice[i].used)
            return true;
    return false;
}

enum { NO_LEDS_SENT = 0xFF };

// Mounted keyboard interfaces.
static struct {
    bool used;
    bool ready;                     // boot protocol set, reports coming
    uint8_t address;
    uint8_t instance;
    hid_keyboard_report_t last;     // previous report, to find the changes
    uint8_t leds;                   // LED report buffer (must outlive the transfer)
    uint8_t leds_sent;              // NO_LEDS_SENT until the first one
} keyboards[CFG_TUH_HID];

static int find_keyboard(uint8_t address, uint8_t instance)
{
    for (int i = 0; i < CFG_TUH_HID; i++)
        if (keyboards[i].used && keyboards[i].address == address
            && keyboards[i].instance == instance)
            return i;
    return -1;
}

static bool any_keyboard(void)
{
    for (int i = 0; i < CFG_TUH_HID; i++)
        if (keyboards[i].used)
            return true;
    return false;
}

static bool report_has_key(const hid_keyboard_report_t *r, uint8_t key)
{
    for (int i = 0; i < 6; i++)
        if (r->keycode[i] == key)
            return true;
    return false;
}

// Feeds the input core the keys that differ between two reports: releases
// first, then presses, so a modifier let go before a key reads right.
static void keyboard_changes(const hid_keyboard_report_t *old, const hid_keyboard_report_t *now)
{
    for (int i = 0; i < 6; i++)
        if (old->keycode[i] != 0 && !report_has_key(now, old->keycode[i]))
            input_key(old->keycode[i], false);
    for (int bit = 0; bit < 8; bit++) {
        uint8_t mask = (uint8_t)(1u << bit);
        if ((old->modifier & mask) && !(now->modifier & mask))
            input_key((uint8_t)(HID_KEY_CONTROL_LEFT + bit), false);
    }
    for (int bit = 0; bit < 8; bit++) {
        uint8_t mask = (uint8_t)(1u << bit);
        if (!(old->modifier & mask) && (now->modifier & mask))
            input_key((uint8_t)(HID_KEY_CONTROL_LEFT + bit), true);
    }
    for (int i = 0; i < 6; i++)
        if (now->keycode[i] != 0 && !report_has_key(old, now->keycode[i]))
            input_key(now->keycode[i], true);
}

// A report with the "too many keys" code in every slot says nothing about
// which keys are down: it is skipped, keeping the previous state.
static bool is_rollover(const hid_keyboard_report_t *r)
{
    return r->keycode[0] >= 0x01 && r->keycode[0] <= 0x03;
}

static void keyboard_report(int slot, const uint8_t *report, uint16_t len)
{
    if (len < sizeof(hid_keyboard_report_t))
        return;
    hid_keyboard_report_t now;
    memcpy(&now, report, sizeof now);
    if (is_rollover(&now))
        return;
    keyboard_changes(&keyboards[slot].last, &now);
    keyboards[slot].last = now;
}

static void send_leds(void)
{
    uint8_t leds = input_keyboard_leds();
    for (int i = 0; i < CFG_TUH_HID; i++) {
        if (!keyboards[i].used || !keyboards[i].ready || keyboards[i].leds_sent == leds)
            continue;
        keyboards[i].leds = leds;
        if (tuh_hid_set_report(keyboards[i].address, keyboards[i].instance, 0,
                               HID_REPORT_TYPE_OUTPUT, &keyboards[i].leds, 1))
            keyboards[i].leds_sent = leds;
    }
}

bool input_start(Framebuffer *fb)
{
    input_core_init(fb);
    tuh_hid_set_default_protocol(HID_PROTOCOL_REPORT);
    const tusb_rhport_init_t host = { .role = TUSB_ROLE_HOST, .speed = TUSB_SPEED_AUTO };
    if (!tusb_rhport_init(BOARD_TUH_RHPORT, &host)) {
        fprintf(stderr, "input: cannot start the USB host\n");
        return false;
    }
    printf("input: USB host running on core 1\n");
    return true;
}

void input_poll(void)
{
    tuh_task();
    send_leds();
}

// Every USB device but hubs (TinyUSB doesn't report those here).
void tuh_mount_cb(uint8_t address)
{
    uint16_t vid = 0, pid = 0;
    tuh_vid_pid_get(address, &vid, &pid);
    printf("input: USB device %u connected (%04x:%04x)\n", address, vid, pid);
}

void tuh_umount_cb(uint8_t address)
{
    printf("input: USB device %u disconnected\n", address);
}

static void mount_keyboard(uint8_t address, uint8_t instance)
{
    int slot = -1;
    for (int i = 0; i < CFG_TUH_HID && slot < 0; i++)
        if (!keyboards[i].used)
            slot = i;
    if (slot < 0) {
        fprintf(stderr, "input: no room for keyboard %u/%u\n", address, instance);
        return;
    }
    keyboards[slot] = (typeof(keyboards[slot])){
        .used = true,
        .address = address,
        .instance = instance,
        .leds_sent = NO_LEDS_SENT,
    };
    input_keyboard_connected(true);
    printf("input: keyboard %u/%u connected\n", address, instance);
    if (tuh_hid_set_protocol(address, instance, HID_PROTOCOL_BOOT))
        return;   // reports start in tuh_hid_set_protocol_complete_cb
    // Most keyboards send boot-layout reports in the report protocol too.
    fprintf(stderr, "input: cannot set keyboard %u/%u to the boot protocol; reading it as is\n",
            address, instance);
    keyboards[slot].ready = true;
    if (!tuh_hid_receive_report(address, instance))
        fprintf(stderr, "input: cannot ask keyboard %u/%u for reports\n", address, instance);
}

void tuh_hid_set_protocol_complete_cb(uint8_t address, uint8_t instance, uint8_t protocol)
{
    int slot = find_keyboard(address, instance);
    if (slot < 0)
        return;
    if (protocol != HID_PROTOCOL_BOOT)
        fprintf(stderr, "input: keyboard %u/%u stayed in protocol %u; reports may be misread\n",
                address, instance, protocol);
    keyboards[slot].ready = true;
    if (!tuh_hid_receive_report(address, instance))
        fprintf(stderr, "input: cannot ask keyboard %u/%u for reports\n", address, instance);
}

void tuh_hid_mount_cb(uint8_t address, uint8_t instance, const uint8_t *report_desc,
                      uint16_t desc_len)
{
    (void)report_desc;
    (void)desc_len;
    uint8_t protocol = tuh_hid_interface_protocol(address, instance);
    if (protocol == HID_ITF_PROTOCOL_KEYBOARD) {
        mount_keyboard(address, instance);
        return;
    }
    if (protocol != HID_ITF_PROTOCOL_MOUSE) {
        printf("input: HID device %u/%u (protocol %u) ignored for now\n", address, instance,
               protocol);
        return;
    }
    int slot = -1;
    for (int i = 0; i < CFG_TUH_HID && slot < 0; i++)
        if (!mice[i].used)
            slot = i;
    if (slot < 0) {
        fprintf(stderr, "input: no room for mouse %u/%u\n", address, instance);
        return;
    }
    mice[slot].used = true;
    mice[slot].address = address;
    mice[slot].instance = instance;
    input_mouse_connected(true);
    printf("input: mouse %u/%u connected\n", address, instance);
    if (!tuh_hid_receive_report(address, instance))
        fprintf(stderr, "input: cannot ask mouse %u/%u for reports\n", address, instance);
}

void tuh_hid_umount_cb(uint8_t address, uint8_t instance)
{
    int keyboard = find_keyboard(address, instance);
    if (keyboard >= 0) {
        keyboard_changes(&keyboards[keyboard].last, &(hid_keyboard_report_t){});
        keyboards[keyboard].used = false;
        printf("input: keyboard %u/%u disconnected\n", address, instance);
        if (!any_keyboard())
            input_keyboard_connected(false);
        return;
    }
    int slot = find_mouse(address, instance);
    if (slot < 0)
        return;
    mice[slot].used = false;
    printf("input: mouse %u/%u disconnected\n", address, instance);
    if (!any_mouse())
        input_mouse_connected(false);
}

void tuh_hid_report_received_cb(uint8_t address, uint8_t instance, const uint8_t *report,
                                uint16_t len)
{
    int keyboard = find_keyboard(address, instance);
    if (keyboard >= 0)
        keyboard_report(keyboard, report, len);
    else if (find_mouse(address, instance) >= 0 && len >= 3) {
        uint8_t buttons = report[0];
        int8_t dx = (int8_t)report[1];
        int8_t dy = (int8_t)report[2];
        int8_t wheel = len >= 4 ? (int8_t)report[3] : 0;
        input_mouse_report(dx, dy, wheel, buttons);
    }
    tuh_hid_receive_report(address, instance);
}
