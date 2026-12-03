// The card in a web page: the host's SPI transfer, the browser mouse and
// keyboard as the card's, and starting the demo. Shared by the developer
// page (shell.html) and the web site's front page (site/index.html), which
// both define `Module` and a <canvas id="screen"> before loading fortuna.js.
"use strict";

const FortunaCard = (() => {
  // One SPI transfer: sends the bytes to the card and returns the bytes it
  // sent back (same count). Responses to a command arrive in a later
  // transfer (send 0xFF).
  function transfer(bytes) {
    const n = bytes.length;
    const tx = Module._malloc(n), rx = Module._malloc(n);
    Module.HEAPU8.set(bytes, tx);
    Module._comm_wasm_transfer(tx, rx, n);
    const reply = Module.HEAPU8.slice(rx, rx + n);
    Module._free(tx);
    Module._free(rx);
    return reply;
  }

  // Sends 0xF0, built by the client library.
  function startDemo() {
    const buf = Module._malloc(1);
    const n = Module._fc_demo(buf, 1);
    const bytes = Module.HEAPU8.slice(buf, buf + n);
    Module._free(buf);
    transfer(bytes);
  }

  // The card's mouse is the browser mouse over the canvas (input_wasm.c):
  // positions go in as framebuffer pixels (the canvas is the framebuffer's
  // size plus any pillar bars, stretched by CSS).
  function startMouse(screen) {
    const toCard = (e) => {
      const r = screen.getBoundingClientRect();
      const pad = Module.screenPad || 0;   // pillar bars (16:9 monitor, 4:3 resolution)
      const width = screen.width - 2 * pad;
      const x = Math.min(Math.max(Math.floor((e.clientX - r.left) * screen.width / r.width) - pad, 0), width - 1);
      const y = Math.floor((e.clientY - r.top) * screen.height / r.height);
      Module._input_wasm_mouse(x, y, e.buttons & 7);
    };
    for (const type of ["mousemove", "mousedown", "mouseup"])
      screen.addEventListener(type, toCard);
    screen.addEventListener("contextmenu", (e) => e.preventDefault());   // right button goes to the card
    screen.addEventListener("wheel", (e) => {
      e.preventDefault();
      if (e.deltaY !== 0)
        Module._input_wasm_wheel(e.deltaY < 0 ? 1 : -1);
    }, { passive: false });
  }

  // KeyboardEvent.code -> USB HID key code (the physical key, so the card's
  // own layout translates it, like a USB keyboard).
  const HID_KEYS = (() => {
    const map = {};
    for (let i = 0; i < 26; i++)
      map["Key" + String.fromCharCode(65 + i)] = 0x04 + i;
    for (let i = 1; i <= 9; i++) {
      map["Digit" + i] = 0x1D + i;
      map["Numpad" + i] = 0x58 + i;
    }
    for (let i = 1; i <= 12; i++)
      map["F" + i] = 0x39 + i;
    Object.assign(map, {
      Digit0: 0x27, Enter: 0x28, Escape: 0x29, Backspace: 0x2A, Tab: 0x2B, Space: 0x2C,
      Minus: 0x2D, Equal: 0x2E, BracketLeft: 0x2F, BracketRight: 0x30, Backslash: 0x31,
      Semicolon: 0x33, Quote: 0x34, Backquote: 0x35, Comma: 0x36, Period: 0x37, Slash: 0x38,
      CapsLock: 0x39, PrintScreen: 0x46, ScrollLock: 0x47, Pause: 0x48, Insert: 0x49,
      Home: 0x4A, PageUp: 0x4B, Delete: 0x4C, End: 0x4D, PageDown: 0x4E, ArrowRight: 0x4F,
      ArrowLeft: 0x50, ArrowDown: 0x51, ArrowUp: 0x52, NumLock: 0x53, NumpadDivide: 0x54,
      NumpadMultiply: 0x55, NumpadSubtract: 0x56, NumpadAdd: 0x57, NumpadEnter: 0x58,
      Numpad0: 0x62, NumpadDecimal: 0x63, IntlBackslash: 0x64, ContextMenu: 0x65,
      NumpadEqual: 0x67, NumpadComma: 0x85, IntlRo: 0x87,
      ControlLeft: 0xE0, ShiftLeft: 0xE1, AltLeft: 0xE2, MetaLeft: 0xE3,
      ControlRight: 0xE4, ShiftRight: 0xE5, AltRight: 0xE6, MetaRight: 0xE7,
    });
    return map;
  })();

  // The card's keyboard is the browser keyboard while the canvas has focus
  // (click it). Keys held when it loses focus are released, since their
  // keyup goes elsewhere. Browser repeats are dropped: the card repeats by
  // itself (terminal mode only).
  function startKeyboard(screen) {
    const held = new Set();
    const key = (pressed) => (e) => {
      const hid = HID_KEYS[e.code];
      if (hid === undefined)
        return;
      e.preventDefault();
      if (e.repeat)
        return;
      if (pressed) held.add(hid); else held.delete(hid);
      Module._input_wasm_key(hid, pressed ? 1 : 0);
    };
    screen.addEventListener("keydown", key(true));
    screen.addEventListener("keyup", key(false));
    screen.addEventListener("blur", () => {
      for (const hid of held)
        Module._input_wasm_key(hid, 0);
      held.clear();
    });
  }

  return { transfer, startDemo, startMouse, startKeyboard };
})();
