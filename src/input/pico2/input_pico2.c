// Input on the Pico 2: TinyUSB in host mode on the native USB port, with a
// hub for keyboard and mouse. Ported from fortuna-vga's firmware/usb. Runs on
// core 1: tuh_init installs the USB interrupt on the core that calls it, and
// input_poll (tuh_task) runs the callbacks below there too.
//
// Mice are asked for the report protocol (most then send the wheel as well)
// and their reports are read with the boot layout: buttons, x, y, wheel,
// like fortuna-vga. A mouse whose reports start with a report ID would be
// misread (doc/OPEN_QUESTIONS.md). Keyboards are ignored until tasks 2.4-2.7.
#include "input/input.h"
#include "input/input_core.h"

#include <pico/time.h>
#include <stdio.h>
#include <tusb.h>

// With CFG_TUSB_OS = OPT_OS_NONE, TinyUSB's delays call this; its own
// definition lives in the TinyUSB BSP (hw/bsp/board.c), which we don't link.
uint32_t tusb_time_millis_api(void)
{
    return to_ms_since_boot(get_absolute_time());
}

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

bool input_start(Framebuffer *fb)
{
    input_core_init(fb);
    tuh_hid_set_default_protocol(HID_PROTOCOL_REPORT);
    if (!tuh_init(BOARD_TUH_RHPORT)) {
        fprintf(stderr, "input: cannot start the USB host\n");
        return false;
    }
    printf("input: USB host running on core 1\n");
    return true;
}

void input_poll(void)
{
    tuh_task();
}

void tuh_hid_mount_cb(uint8_t address, uint8_t instance, const uint8_t *report_desc,
                      uint16_t desc_len)
{
    (void)report_desc;
    (void)desc_len;
    uint8_t protocol = tuh_hid_interface_protocol(address, instance);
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
    if (find_mouse(address, instance) >= 0 && len >= 3) {
        uint8_t buttons = report[0];
        int8_t dx = (int8_t)report[1];
        int8_t dy = (int8_t)report[2];
        int8_t wheel = len >= 4 ? (int8_t)report[3] : 0;
        input_mouse_report(dx, dy, wheel, buttons);
    }
    tuh_hid_receive_report(address, instance);
}
