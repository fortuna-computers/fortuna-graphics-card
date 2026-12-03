# Fortuna Graphics Card

A 16-color VGA graphics card built on a Raspberry Pi Pico 2. Plug in a monitor, a USB keyboard and
a mouse; a host computer then uses it as a serial terminal (UART, VT220/xterm) or draws on it
with short graphics commands over SPI: shapes, text, images, double buffering and windows.

The same C code runs on the Pico 2, in an SDL3 emulator on the PC, in a headless test emulator,
and in the browser as WebAssembly.

[![The card's demo menu: click to run it in your browser](tests/reference/demo_menu.png)](https://fortuna-computers.github.io/fortuna-graphics-card/)

**[Try it in your browser](https://fortuna-computers.github.io/fortuna-graphics-card/)**, and
read about the schematic, modes, communication and the API on the same site.

<p>
  <img src="site/img/desk.jpg" width="49%" alt="The card driving a monitor, with a USB keyboard and mouse">
  <img src="site/img/board.jpg" width="49%" alt="The card's perfboard: Pico 2, USB hub, VGA connector, host connectors and buzzer">
</p>

## Building

```
make help     # every target
make          # SDL and test emulators, tools and tests (needs SDL3)
make test     # run the tests
make run      # start the SDL emulator
make wasm     # WebAssembly build (needs Emscripten)
make site     # the web site, in build/site
```

The Pico 2 firmware is built from `platforms/pico2/` with the Pico SDK. Design notes and the
protocol are in [`doc/`](doc/).
