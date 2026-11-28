// Input virtual module: keyboard and mouse. One implementation per platform,
// chosen at build time (Pico 2: TinyUSB host; SDL window; WebAssembly canvas;
// test emulator: the test feeds reports itself). Each one only talks to the
// devices and feeds raw reports into the shared input core (input_core.h),
// which keeps the pointer on screen and queues the events for Core 0.
//
// Runs on Core 1 (the main thread in the visual emulator), next to the
// output. Only the mouse so far; the keyboard comes with tasks 2.4-2.7.
#pragma once

#include "framebuffer/framebuffer.h"

// Starts the input devices; mouse movement moves fb's pointer. Call on Core 1
// after output_start. Returns false, after logging why, if input cannot
// start (the card still runs, without input).
bool input_start(Framebuffer *fb);

// Core 1 loop: services the devices (Pico: TinyUSB; SDL: the OS cursor's
// visibility). Nothing to do in the test and WebAssembly builds.
void input_poll(void);
