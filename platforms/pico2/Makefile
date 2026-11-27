# ---------------------------------------------------------------------------
# Fortuna Pico 2 firmware. Adapted from digital-bench sample/pico.
#
# The real build system is the Pico SDK (CMake); this Makefile is a thin
# wrapper so every sample on the bench is used the same way.
#
#   make          build build/$(BOARD)/fortuna.elf (and .uf2/.bin)
#   make check    verify the Pi can talk to the chip over SWD (writes nothing)
#   make flash    program the flash over SWD (and run the new firmware)
#   make serial   serial terminal on the USB port (picocom, Ctrl-A Ctrl-X exits)
#   make uart     serial terminal on the Pi's UART pins (GPIO14/15)
#   make size     show memory usage
#   make reset    reset the chip over SWD
#   make clean    remove build/$(BOARD)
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

BUILD_DIR    = build/$(BOARD)
ELF          = $(BUILD_DIR)/fortuna.elf

# --- Programmer (Raspberry Pi GPIOs, SWD bit-banged by OpenOCD) --------------
# SWDIO = GPIO24, SWCLK = GPIO25 (see interface/raspberrypi-swd.cfg in OpenOCD)
# The OpenOCD target file depends on the chip.
CHIP         = $(if $(filter pico2% %rp2350%,$(BOARD)),rp2350,rp2040)
SWD_SPEED    = 1000
OPENOCD      = openocd -f interface/raspberrypi-swd.cfg -f target/$(CHIP).cfg \
               -c "adapter speed $(SWD_SPEED)"

# --- USB serial terminal -----------------------------------------------------
# The firmware's printf appears as a USB CDC serial port; the baud rate is
# irrelevant. By default the port is found by its stable name in
# /dev/serial/by-id (any Pico model; the first one if several are connected),
# which does not depend on the ttyACM number. Set PORT to force a device, e.g.
#   make serial PORT=/dev/ttyACM1
# The port disappears while the chip reboots, so `make serial` waits for it.
PORT         =
PORT_GLOB    = /dev/serial/by-id/usb-Raspberry_Pi_Pico*
BAUD         = 115200

# --- Pi UART -----------------------------------------------------------------
# `make uart` talks to the Pico's UART0 (GP0 = TX, GP1 = RX) through the Pi's
# own UART (TXD = GPIO14, RXD = GPIO15), instead of the USB port. Same BAUD.
UART_DEV     = /dev/serial0

# ---------------------------------------------------------------------------

.PHONY: all bear check flash serial uart size reset clean distclean

all:
	cmake -S . -B $(BUILD_DIR) -G Ninja -DPICO_BOARD=$(BOARD)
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

serial:
	@p="$(PORT)"; echo -n "Waiting for the Pico's serial port..."; \
	for i in $$(seq 50); do \
	    [ -n "$(PORT)" ] || p=$$(ls $(PORT_GLOB) 2>/dev/null | head -n1); \
	    [ -c "$$p" ] && break; sleep 0.2; \
	done; \
	[ -c "$$p" ] || { echo " not found"; exit 1; }; \
	echo " $$p (Ctrl-A Ctrl-X to quit)"; sleep 0.3; \
	exec picocom -b $(BAUD) --imap lfcrlf "$$p"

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
