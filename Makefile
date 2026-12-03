# ---------------------------------------------------------------------------
# Fortuna make targets. `make help` prints this block.
#
# PC: emulators and tests (build/pc)
#   make              build the SDL and test emulators and the tests
#   make test         build, then run the tests (CTest)
#   make update-refs  rewrite tests/reference/*.png from the current output
#                     (look at them before committing)
#   make run          start the SDL visual emulator in terminal mode: UART on
#                     TCP port 5551, SPI on 5550, prints each command it runs
#                     (SDL_ARGS="--port N --uart-port N --baud N --spi-hz HZ
#                      --no-spi-limit --quiet --bell --scale S
#                      --screenshot-dir DIR --demo")
#   make shell        a shell on the running emulator's terminal (second
#                     terminal; TERM_ARGS="--tcp otherhost:5551 -- htop")
#   make skeleton     send the skeleton picture to the running emulator
#                     (second terminal; HOST_ARGS="--tcp otherhost:5550")
#   make fonts        regenerate the built-in fonts (src/fonts/builtin/*.c)
#                     from the sheets in data/fonts/ (look at the diff)
#   make layouts      regenerate the keyboard layouts (src/input/layouts/*.c)
#                     from the system's XKB data (needs libxkbcommon; look
#                     at the diff)
#   make bear         write compile_commands.json (for clangd) in the root
#   make clean        remove build/pc, build/wasm and build/host
#
# WebAssembly (build/wasm, needs Emscripten)
#   make wasm         build the WebAssembly target
#   make serve        build, then serve on http://localhost:8000/fortuna.html
#
# Web site (build/site; GitHub Pages builds it with .github/workflows/pages.yml)
#   make site         assemble the site: pages from site/, the API page from
#                     the demo's tables (tools/site-api), screenshots from
#                     tests/reference/, and the wasm build if there is one
#                     (make wasm first, for the emulator)
#   make site-serve   build, then serve on http://localhost:8000/
#   CMAKE_ARGS="-DFORTUNA_SDL=OFF" builds the PC side without SDL3
#
# Bench Pi: host program over real SPI (build/host, no SDL3 needed)
#   make host         build the client library and fortuna-host
#   make spi          build, then send the skeleton picture to the Pico over
#                     SPI (HOST_SPI_ARGS="/dev/spidev0.0 --speed 1000000");
#                     fortuna-host and fortuna-term default to the real card
#                     (SPI /dev/spidev0.0, UART /dev/serial0), --tcp = emulator
#   make pico-shell   a shell on the Pico's terminal over the Pi's UART
#                     (PICO_TERM_ARGS="--serial /dev/serial0 --baud 115200")
#
# Bench Pi: Pico 2 firmware (runs make in platforms/pico2)
#   make pico         build the firmware
#   make flash        build and program it over SWD, then run it
#   make log          show the firmware's printf output (RTT over SWD,
#                     Ctrl-C exits; stop it before flashing)
#   make check        verify the Pi can talk to the chip over SWD (writes nothing)
#   make reset        reset the chip over SWD
#   make size         show firmware memory usage
#   make uart         serial terminal on the Pi's UART pins (GPIO14/15),
#                     for terminal mode (Ctrl-A Ctrl-X exits)
#   make pico-clean      remove the firmware build for the current board
#   make pico-distclean  remove the firmware builds for all boards
#   Variables reach the Pico Makefile too, e.g. make flash BOARD=pico
# ---------------------------------------------------------------------------

BUILD_TYPE = Debug
PC_DIR     = build/pc
WASM_DIR   = build/wasm
PORT       = 8000
HOST_DIR   = build/host
SITE_DIR   = build/site
WASM_OUT   = $(WASM_DIR)/platforms/wasm

.PHONY: all help test update-refs run skeleton shell pico-shell wasm serve host spi bear clean fonts layouts \
        site site-serve pico check flash log uart size reset pico-clean pico-distclean

all:
	cmake -S . -B $(PC_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(CMAKE_ARGS)
	cmake --build $(PC_DIR)

# Prints the comment block at the top of this file.
help:
	@sed -n '3,/^# ----/p' $(firstword $(MAKEFILE_LIST)) | sed '$$d; s/^# \{0,1\}//'

test: all
	ctest --test-dir $(PC_DIR) --output-on-failure

update-refs: all
	FORTUNA_UPDATE_REFS=1 ctest --test-dir $(PC_DIR) --output-on-failure

run: all
	$(PC_DIR)/platforms/sdl/fortuna-sdl $(SDL_ARGS)

BUILTIN_FONTS = fortuna toshiba vga ibm tiny5
fonts:
	cmake -S . -B $(PC_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	cmake --build $(PC_DIR) --target fvf-convert
	for f in $(BUILTIN_FONTS); do \
	  $(PC_DIR)/tools/fvf-convert --c $$f data/fonts/$$f.png data/fonts/$$f.txt \
	    src/fonts/builtin/$$f.c || exit 1; \
	done

# LABEL=XKB layout(variant), the first is the default. The labels show in
# the setup menu (14 columns at most).
BUILTIN_LAYOUTS = US=us "US Intl=us(intl)" ABNT2=br UK=gb German=de French=fr \
                  Spanish=es Italian=it Portuguese=pt
layouts:
	cmake -S . -B $(PC_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	cmake --build $(PC_DIR) --target xkb-convert
	$(PC_DIR)/tools/xkb-convert src/input/layouts $(BUILTIN_LAYOUTS)

HOST_ARGS = --tcp localhost:5550
skeleton: all
	$(PC_DIR)/tools/fortuna-host $(HOST_ARGS)

TERM_ARGS = --tcp localhost:5551
shell: all
	$(PC_DIR)/tools/fortuna-term $(TERM_ARGS)

PICO_TERM_ARGS = --serial /dev/serial0 --baud 115200
pico-shell: host
	$(HOST_DIR)/tools/fortuna-term $(PICO_TERM_ARGS)

wasm:
	emcmake cmake -S . -B $(WASM_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	cmake --build $(WASM_DIR)

serve: wasm
	@echo "Open http://localhost:$(PORT)/fortuna.html"
	python3 -m http.server $(PORT) -d $(WASM_DIR)/platforms/wasm

# Screenshots: every img/NAME.png a page names comes from site/img/ or,
# failing that, tests/reference/NAME.png. The developer page (shell.html,
# built as fortuna.html) is the site's "Web emulator" page.
site: all
	mkdir -p $(SITE_DIR)/img
	cp site/*.html site/style.css $(SITE_DIR)/
	cp site/img/* $(SITE_DIR)/img/
	$(PC_DIR)/tools/site-api site/api.html $(SITE_DIR)
	for f in $$(grep -oh 'img/[a-z0-9_]*\.png' site/*.html | sort -u); do \
	    [ -f site/$$f ] || cp tests/reference/$${f#img/} $(SITE_DIR)/$$f || exit 1; \
	done
	@if [ -f $(WASM_OUT)/fortuna.wasm ]; then \
	    cp $(WASM_OUT)/fortuna.js $(WASM_OUT)/fortuna.wasm $(WASM_OUT)/card.js $(SITE_DIR)/ && \
	    cp $(WASM_OUT)/fortuna.html $(SITE_DIR)/emulator.html; \
	else \
	    echo "site: no wasm build in $(WASM_OUT): the emulator is missing (make wasm)"; \
	fi

site-serve: site
	@echo "Open http://localhost:$(PORT)/"
	python3 -m http.server $(PORT) -d $(SITE_DIR)

host:
	cmake -S . -B $(HOST_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) -DFORTUNA_HOST_ONLY=ON
	cmake --build $(HOST_DIR)

# CMake always writes the compile database (CMakeLists.txt); the symlink
# keeps it current whenever the PC build reconfigures.
bear:
	cmake -S . -B $(PC_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)
	ln -sf $(PC_DIR)/compile_commands.json compile_commands.json

HOST_SPI_ARGS =
spi: host
	$(HOST_DIR)/tools/fortuna-host --spi $(HOST_SPI_ARGS)

clean:
	rm -rf $(PC_DIR) $(WASM_DIR) $(HOST_DIR)

PICO_DIR = platforms/pico2

pico:
	$(MAKE) -C $(PICO_DIR) all

check flash log uart size reset:
	$(MAKE) -C $(PICO_DIR) $@

pico-clean:
	$(MAKE) -C $(PICO_DIR) clean

pico-distclean:
	$(MAKE) -C $(PICO_DIR) distclean
