# ---------------------------------------------------------------------------
# Fortuna, PC side. Thin wrapper over CMake/Ninja.
#
#   make            build the SDL and test emulators and the tests (build/pc)
#   make test       build, then run the tests (CTest)
#   make run        build, then start the SDL visual emulator
#   make update-refs  rewrite tests/reference/*.png from the current output
#   make wasm       build the WebAssembly target (build/wasm)
#   make serve      build wasm, then serve it on http://localhost:$(PORT)
#   make bear       write compile_commands.json (for clangd) in the root
#   make flash      build the Pico 2 firmware and program it over SWD
#   make clean      remove build/pc and build/wasm
#
# The Pico 2 firmware is a separate Pico SDK project with its own
# Makefile in platforms/pico2 (built on the bench Pi); `make flash` here
# just runs `make flash` there.
# ---------------------------------------------------------------------------

BUILD_TYPE = Debug
PC_DIR     = build/pc
WASM_DIR   = build/wasm
PORT       = 8000

.PHONY: all test update-refs run wasm serve bear flash clean

all:
	cmake -S . -B $(PC_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	cmake --build $(PC_DIR)

test: all
	ctest --test-dir $(PC_DIR) --output-on-failure

update-refs: all
	FORTUNA_UPDATE_REFS=1 ctest --test-dir $(PC_DIR) --output-on-failure

run: all
	$(PC_DIR)/platforms/sdl/fortuna-sdl

wasm:
	emcmake cmake -S . -B $(WASM_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	cmake --build $(WASM_DIR)

serve: wasm
	@echo "Open http://localhost:$(PORT)/fortuna.html"
	python3 -m http.server $(PORT) -d $(WASM_DIR)/platforms/wasm

# CMake writes the compile database itself (complete, no rebuild needed);
# the symlink keeps it current whenever the PC build reconfigures.
bear:
	cmake -S . -B $(PC_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
	ln -sf $(PC_DIR)/compile_commands.json compile_commands.json

flash:
	$(MAKE) -C platforms/pico2 flash

clean:
	rm -rf $(PC_DIR) $(WASM_DIR)
