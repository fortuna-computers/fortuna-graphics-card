# Pico 2 firmware: a Pico SDK project of its own (the SDK brings its own
# toolchain), separate from the PC/wasm build in the root. Use the Makefile in
# this directory. Adapted from digital-bench's sample/pico.
cmake_minimum_required(VERSION 3.25)

set(PICO_BOARD pico2 CACHE STRING "Board type")
include(pico_sdk_import.cmake)

project(fortuna C CXX ASM)
pico_sdk_init()

set(FORTUNA_ROOT ${CMAKE_CURRENT_LIST_DIR}/../..)
set(FORTUNA_SRC ${FORTUNA_ROOT}/src)
set(FORTUNA_WORK_COUNTERS OFF)   # only the emulators model drawing time
include(${FORTUNA_ROOT}/cmake/fortuna.cmake)
# The SDK's sources use GNU extensions (asm). Our own code still gets
# -Wpedantic, which flags them.
set(CMAKE_C_EXTENSIONS ON)

# Portable modules (framebuffer, comm), shared with the PC build.
add_subdirectory(${FORTUNA_SRC} fortuna_src)
# The client library: the demo shows the bytes of its example commands.
add_subdirectory(${FORTUNA_ROOT}/client fortuna_client)

set(FORTUNA_PICO_SOURCES main.c fault.c stdio_wrap.c
    ${FORTUNA_SRC}/output/pico_vga/output_pico_vga.c
    ${FORTUNA_SRC}/output/pico_vga/ddc.c
    ${FORTUNA_SRC}/input/pico2/input_pico2.c
    ${FORTUNA_SRC}/comm/pico2/comm_pico2.c
    ${FORTUNA_SRC}/sysinfo/pico2/sysinfo_pico2.c
    ${FORTUNA_SRC}/config/pico2/config_storage_pico2.c)
# make BENCH=1: the frame-budget benchmark (bench.c) instead of the card.
option(FORTUNA_BENCH "Build the frame-budget benchmark instead of the card" OFF)
if(FORTUNA_BENCH)
    list(APPEND FORTUNA_PICO_SOURCES bench.c)
endif()
add_executable(fortuna ${FORTUNA_PICO_SOURCES})
target_compile_definitions(fortuna PRIVATE FORTUNA_BENCH=$<BOOL:${FORTUNA_BENCH}>)
# tusb_config.h for TinyUSB (USB host for keyboard and mouse) is next to input_pico2.c.
target_include_directories(fortuna PRIVATE ${FORTUNA_SRC} ${FORTUNA_SRC}/input/pico2)
target_link_libraries(fortuna PRIVATE
    fortuna_framebuffer fortuna_comm fortuna_input fortuna_terminal fortuna_edid
    pico_stdlib pico_multicore pico_flash hardware_flash hardware_pio hardware_dma hardware_irq hardware_spi hardware_uart hardware_i2c
    tinyusb_host)
# The pointer overlay runs in the video interrupt: pointer.c puts it in RAM.
target_compile_definitions(fortuna_framebuffer PRIVATE FORTUNA_PICO=1)
# The SDK's libraries are INTERFACE libraries: their sources compile inside
# this target, so warnings go on our own source files, not the target.
set_source_files_properties(${FORTUNA_PICO_SOURCES} PROPERTIES
    COMPILE_OPTIONS "${FORTUNA_WARNINGS}")
# pico_atomic's <stdatomic.h> wrapper uses #include_next (a GCC extension) and,
# unlike the other SDK headers, isn't on the system include path, so
# -Wpedantic flags it. Treat it as the system header it stands in for.
# TinyUSB's headers aren't on the system include path either, and aren't
# written for -Wpedantic.
target_include_directories(fortuna SYSTEM PRIVATE
    ${PICO_SDK_PATH}/src/rp2_common/pico_atomic/include
    ${PICO_SDK_PATH}/lib/tinyusb/src)

foreach (program hsync vsync rgb)
    pico_generate_pio_header(fortuna ${FORTUNA_SRC}/output/pico_vga/${program}.pio)
endforeach ()

# printf goes to RTT over the SWD wire (make log), never to the UART (VT220
# terminal) or USB (keyboard/mouse host): see doc/DECISIONS.md.
pico_enable_stdio_usb(fortuna 0)
pico_enable_stdio_uart(fortuna 0)
pico_enable_stdio_rtt(fortuna 1)
# fprintf too (stdio_wrap.c): newlib's own formatter lacks %zu and crashed on it.
target_link_options(fortuna PRIVATE -Wl,--wrap=fprintf)

# malloc returns NULL when out of memory instead of panicking: callers check
# it, and sysinfo probes the largest free block with failing mallocs.
target_compile_definitions(fortuna PRIVATE PICO_MALLOC_PANIC=0)

# Each core's stack gets its whole 4 KB scratch bank (core 0: SCRATCH_Y,
# core 1: SCRATCH_X, right below it), with the stack limit (MSPLIM) at its
# bottom: an overflow is a hard fault that fault.c reports, not one core
# silently writing over the other's stack.
target_compile_definitions(fortuna PRIVATE PICO_STACK_SIZE=0x1000 PICO_USE_STACK_GUARDS=1)

# 201.6 MHz (150 by default): a whole multiple of both VGA pixel clocks, 25.2 MHz
# (640x480) and 33.6 MHz (848x480), so every PIO divider is an integer
# (output_pico_vga.c). PLL: 12 MHz x 84 = 1008 MHz VCO, / 5 / 1. The SDK
# raises the core voltage to 1.15 V for it.
target_compile_definitions(fortuna PRIVATE
    SYS_CLK_HZ=201600000 PLL_SYS_VCO_FREQ_HZ=1008000000 PLL_SYS_POSTDIV1=5 PLL_SYS_POSTDIV2=1
    SYS_CLK_VREG_VOLTAGE_AUTO_ADJUST=1 SYS_CLK_VREG_VOLTAGE_MIN=VREG_VOLTAGE_1_15)

pico_add_extra_outputs(fortuna)   # .uf2, .bin, .map
