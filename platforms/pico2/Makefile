# ---------------------------------------------------------------------------
# Fortuna Pico 2 firmware. Adapted from digital-bench sample/pico.
#
# The real build system is the Pico SDK (CMake); this Makefile is a thin
# wrapper so every sample on the bench is used the same way.
#
#   make          build build/$(BOARD)/fortuna.elf (and .uf2/.bin)
#   make check    verify the Pi can talk to the chip over SWD (writes nothing)
#   make flash    program the flash over SWD (and run the new firmware)
#   make log      show the firmware's printf output (RTT over SWD, Ctrl-C exits)
#   make uart     serial terminal on the Pi's UART pins (GPIO14/15)
#   make size     show memory usage
#   make reset    reset the chip over SWD
#   make clean    remove build/$(BOARD)
#   make BENCH=1 flash   the frame-budget benchmark instead of the card (bench.c)
#   make bear     full rebuild under bear to write compile_commands.json (clangd)
#   make distclean  remove build/ for all boards
#
# `make fuse` and `make readfuse` do not exist: the Pico has no fuses to set.
#
# Any variable can be overridden from the command line, e.g.
#   make flash BOARD=pico
# Each board builds in its own directory, so switching boards needs no clean.
# ---------------------------------------------------------------------------

# --- Board -----------------------------------------------------------------
# pico2 (RP2350), pico2_w, pico (RP2040), pico_w, or any other name from
# $(PICO_SDK_PATH)/src/boards/include/boards. The chip is detected from it.
BOARD        = pico2

# --- Pico SDK --------------------------------------------------------------
PICO_SDK_PATH ?= $(HOME)/pico/pico-sdk
export PICO_SDK_PATH

# BENCH=1: the frame-budget benchmark (bench.c) in its own build directory;
# flash it, read the figures with `make log BENCH=1`, then flash the card again.
BENCH        = 0
BUILD_DIR    = build/$(BOARD)$(if $(filter 1,$(BENCH)),-bench)
ELF          = $(BUILD_DIR)/fortuna.elf

# --- Programmer (Raspberry Pi GPIOs, SWD bit-banged by OpenOCD) --------------
# SWDIO = GPIO24, SWCLK = GPIO25 (see interface/raspberrypi-swd.cfg in OpenOCD)
# The OpenOCD target file depends on the chip.
CHIP         = $(if $(filter pico2% %rp2350%,$(BOARD)),rp2350,rp2040)
SWD_SPEED    = 1000
OPENOCD      = openocd -f interface/raspberrypi-swd.cfg -f target/$(CHIP).cfg \
               -c "adapter speed $(SWD_SPEED)"

# --- Log (RTT) ----------------------------------------------------------------
# printf goes to a SEGGER RTT buffer in the chip's RAM; OpenOCD finds it by
# scanning RAM for its "SEGGER RTT" id and serves it on a local TCP port, which
# nc prints. Works while the firmware runs (no halt). The scan covers all of
# the RP2350's 520 KB SRAM.
RTT_RAM      = 0x20000000 0x82000
RTT_PORT     = 19021
BAUD         = 115200

# --- Pi UART -----------------------------------------------------------------
# `make uart` talks to the Pico's UART0 (GP0 = TX, GP1 = RX) through the Pi's
# own UART (TXD = GPIO14, RXD = GPIO15). The firmware prints nothing there; it
# is for terminal mode (task 9).
UART_DEV     = /dev/serial0

# ---------------------------------------------------------------------------

.PHONY: all bear check flash log uart size reset clean distclean

all:
	cmake -S . -B $(BUILD_DIR) -G Ninja -DPICO_BOARD=$(BOARD) -DFORTUNA_BENCH=$(if $(filter 1,$(BENCH)),ON,OFF)
	cmake --build $(BUILD_DIR)
	@$(MAKE) --no-print-directory size

# Rebuild everything under bear so every compiler call is recorded in
# compile_commands.json (read by clangd, e.g. in nvim). Needs `bear`.
bear:
	cmake -S . -B $(BUILD_DIR) -G Ninja -DPICO_BOARD=$(BOARD)
	cmake --build $(BUILD_DIR) --target clean
	bear --output compile_commands.json -- cmake --build $(BUILD_DIR)

# Talk to the chip without writing anything: OpenOCD connects over SWD and
# lists the cores; fails if there is no answer.
check:
	$(OPENOCD) -c "init; targets; exit"

# "reset halt; resume" instead of "reset run": OpenOCD's plain reset leaves core 1 stuck in
# the bootrom, so multicore_launch_core1() never really starts it (no VGA signal).
flash: all
	$(OPENOCD) -c "program $(ELF) verify; reset halt; resume; exit"

# OpenOCD runs in the background; stopping nc (Ctrl-C) stops it too.
log:
	@$(OPENOCD) -c "init; rtt setup $(RTT_RAM) {SEGGER RTT}; rtt start; \
	    rtt server start $(RTT_PORT) 0" >$(BUILD_DIR)/openocd-rtt.log 2>&1 & \
	pid=$$!; trap "kill $$pid 2>/dev/null" EXIT INT TERM; \
	for i in $$(seq 30); do nc -z localhost $(RTT_PORT) 2>/dev/null && break; sleep 0.2; done; \
	nc -z localhost $(RTT_PORT) 2>/dev/null \
	    || { echo "RTT not available, see $(BUILD_DIR)/openocd-rtt.log"; exit 1; }; \
	echo "Pico log (RTT on port $(RTT_PORT)), Ctrl-C to quit"; \
	nc localhost $(RTT_PORT)

uart:
	@echo "Pi UART on $(UART_DEV) at $(BAUD) baud. Press Ctrl-A Ctrl-X to quit."
	picocom -b $(BAUD) --imap lfcrlf $(UART_DEV)

size:
	arm-none-eabi-size $(ELF)

reset:
	$(OPENOCD) -c "init; reset halt; resume; exit"

clean:
	rm -rf $(BUILD_DIR)

distclean:
	rm -rf build
