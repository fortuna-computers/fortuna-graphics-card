# Settings shared by the top-level (PC/wasm) project and the Pico 2 project.

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Warnings for our own code only (not the SDKs or vendored headers).
set(FORTUNA_WARNINGS -Wall -Wextra -Wpedantic -Werror)
function(fortuna_warnings target)
    target_compile_options(${target} PRIVATE ${FORTUNA_WARNINGS})
endfunction()

# Pixel format, fixed per binary so pixel access can be inlined.
# Version 1 supports only 4 bpp; 8 bpp comes later.
set(FORTUNA_BPP 4 CACHE STRING "Framebuffer bits per pixel")
if (NOT FORTUNA_BPP STREQUAL "4")
    message(FATAL_ERROR "FORTUNA_BPP=${FORTUNA_BPP} is not supported (only 4)")
endif ()

# Count pixels drawn, for the visual emulator's model of the Pico's drawing
# time. The Pico project turns it off: the real card needs no model.
option(FORTUNA_WORK_COUNTERS "Count pixels drawn (emulator timing model)" ON)

# Communication queues (doc/modules/communication.md).
set(FORTUNA_SPI_QUEUE_SIZE 8192 CACHE STRING "SPI receive queue size in bytes")
set(FORTUNA_EVENT_QUEUE_SIZE 64 CACHE STRING "Event queue size in events")

# Cap on the memory of uploaded images and fonts (slot_memory.h), in bytes;
# 0 = only malloc decides (the Pico 2). The emulators set it to a Pico 2's
# free memory in 640x480 single-buffer mode (sysinfo_emulator.c checks it).
set(FORTUNA_SLOT_BUDGET 0 CACHE STRING "Slot memory budget in bytes (0 = none)")
