# ---------------------------------------------------------------------------
# Fortuna, PC side. Thin wrapper over CMake/Ninja.
#
#   make            build the SDL and test emulators and the tests (build/pc)
#   make test       build, then run the tests (CTest)
#   make run        build, then start the SDL visual emulator: black screen,
#                   waits on TCP port 5550, prints each command it runs
#                   (SDL_ARGS="--port N --no-spi-limit --quiet" to change)
#   make skeleton   run the skeleton host program against the running emulator
#                   (in a second terminal; HOST_ARGS="--tcp otherhost:5550")
#   make update-refs  rewrite tests/reference/*.png from the current output
#   make wasm       build the WebAssembly target (build/wasm)
#   make serve      build wasm, then serve it on http://localhost:$(PORT)
#   make host       build only the client library and host tools (build/host),
#                   e.g. fortuna-host on the bench Pi, which has no SDL3
#   make bear       write compile_commands.json (for clangd) in the root
#   make clean      remove build/pc and build/wasm
#
# Pico 2 firmware: a separate Pico SDK project with its own Makefile in
# platforms/pico2 (built on the bench Pi). These targets run it from here:
#
#   make pico       build the firmware (make all there)
#   make check      verify the Pi can talk to the chip over SWD (writes nothing)
#   make flash      build and program the flash over SWD (and run it)
#   make serial     serial terminal on the USB port (Ctrl-A Ctrl-X exits)
#   make uart       serial terminal on the Pi's UART pins (GPIO14/15)
#   make size       show memory usage
#   make reset      reset the chip over SWD
#   make pico-clean      remove the firmware build for the current board
#   make pico-distclean  remove the firmware builds for all boards
#
# Variables given on the command line reach the Pico Makefile too, e.g.
#   make serial PORT=/dev/ttyACM1     make flash BOARD=pico
# ---------------------------------------------------------------------------

BUILD_TYPE = Debug
PC_DIR     = build/pc
WASM_DIR   = build/wasm
PORT       = 8000
HOST_DIR   = build/host

.PHONY: all test update-refs run skeleton wasm serve host bear clean \
        pico check flash serial uart size reset pico-clean pico-distclean

all:
	cmake -S . -B $(PC_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	cmake --build $(PC_DIR)

test: all
	ctest --test-dir $(PC_DIR) --output-on-failure

update-refs: all
	FORTUNA_UPDATE_REFS=1 ctest --test-dir $(PC_DIR) --output-on-failure

run: all
	$(PC_DIR)/platforms/sdl/fortuna-sdl $(SDL_ARGS)

HOST_ARGS = --tcp localhost:5550
skeleton: all
	$(PC_DIR)/tools/fortuna-host $(HOST_ARGS)

wasm:
	emcmake cmake -S . -B $(WASM_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	cmake --build $(WASM_DIR)

serve: wasm
	@echo "Open http://localhost:$(PORT)/fortuna.html"
	python3 -m http.server $(PORT) -d $(WASM_DIR)/platforms/wasm

host:
	cmake -S . -B $(HOST_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) -DFORTUNA_HOST_ONLY=ON
	cmake --build $(HOST_DIR)

# CMake writes the compile database itself (complete, no rebuild needed);
# the symlink keeps it current whenever the PC build reconfigures.
bear:
	cmake -S . -B $(PC_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
	ln -sf $(PC_DIR)/compile_commands.json compile_commands.json

clean:
	rm -rf $(PC_DIR) $(WASM_DIR) $(HOST_DIR)

PICO_DIR = platforms/pico2

pico:
	$(MAKE) -C $(PICO_DIR) all

check flash serial uart size reset:
	$(MAKE) -C $(PICO_DIR) $@

pico-clean:
	$(MAKE) -C $(PICO_DIR) clean

pico-distclean:
	$(MAKE) -C $(PICO_DIR) distclean
