// TinyUSB configuration for the Pico 2 input: host mode on the native USB
// port, through a hub, HID only (keyboard and mouse). From fortuna-vga's
// firmware/usb/tusb_config.h. The Pico SDK's tinyusb targets set CFG_TUSB_MCU.
#pragma once

#include <pico.h>   // TinyUSB's RP2040 port uses the SDK's __not_in_flash

#ifndef CFG_TUSB_MCU
#error CFG_TUSB_MCU must be defined (link tinyusb_host)
#endif

// CFG_TUSB_OS (OPT_OS_PICO) and CFG_TUSB_DEBUG (0) come from the Pico SDK's
// tinyusb targets. OPT_OS_NONE stalls TinyUSB master's host driver after the
// first SETUP on the Pico 2. Debug level 1 is safe; level 2 breaks enumeration.
#define CFG_TUSB_RHPORT0_MODE OPT_MODE_HOST
#define BOARD_TUH_RHPORT 0

#ifndef CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_SECTION
#endif
#ifndef CFG_TUSB_MEM_ALIGN
#define CFG_TUSB_MEM_ALIGN __attribute__((aligned(4)))
#endif

#define CFG_TUH_ENABLED 1
#define CFG_TUH_MAX_SPEED OPT_MODE_DEFAULT_SPEED
#define CFG_TUH_ENUMERATION_BUFSIZE 256

#define CFG_TUH_HUB 1                               // one hub, for keyboard + mouse
#define CFG_TUH_DEVICE_MAX (CFG_TUH_HUB ? 5 : 1)    // a hub typically has 4 ports
#define CFG_TUH_CDC 0
#define CFG_TUH_MSC 0
#define CFG_TUH_VENDOR 0
#define CFG_TUH_HID 4                               // keyboard + mouse can take 3-4 interfaces
#define CFG_TUH_HID_EPIN_BUFSIZE 64
#define CFG_TUH_HID_EPOUT_BUFSIZE 64
