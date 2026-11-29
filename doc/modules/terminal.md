# Terminal module (final)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [tasks](../tasks.md) section 9.

- VT220-compatible terminal mode using the full libvterm, including its screen layer (about 110 KB for a 91x34 screen with the alternate screen, with one character per cell: combining characters are dropped; terminal mode releases the slot memory of images and fonts to make room).
- Can be wired to the RX/TX pins of a Raspberry Pi or to an FTDI cable on a PC.
- UTF-8 support with a subset of characters (Latin-1, box drawing, symbols); missing characters become a replacement character.
- Keyboard layout is chosen in the setup menu; the layout tables belong to the input module (see [input.md](input.md)).
- Setup menu, opened with Ctrl+F12: font, keyboard layout, UART speed, resolution and other options. A centered box over the terminal (`src/terminal/setup.c`): Up/Down pick an item, Left/Right step its value (wrapping around); Esc, Enter or Ctrl+F12 close it. The box sits on the cell grid and the cells under it aren't drawn while it is open (no blinking when a value changes); colors, bold, italic and cursor show behind it at once; font, resolution and UART speed apply when it closes. While it is open, UART bytes still reach libvterm (drawn when it closes), keys don't reach the remote side, and the mouse is ignored. Items: font (built-in fonts), resolution (those the output supports), UART speed, keyboard layout (applies at once, in both modes), cursor shape (block, underline, bar), cursor blink, bold, italic, bell, text color and background (card colors; default white on black), and which card color gray (ANSI 8 and the mid grays of 256-color and true color; default sky blue) shows as. Light gray (ANSI 7) is always white. Settings live in RAM until task 4 saves them (`TerminalSettings` in `terminal.h`).
- No factory-reset key combination and no resolution-change confirmation. The setup menu only offers resolutions that the current output supports.
- No scrollback: lines that scroll off the top of the screen are discarded.
- Color support: the 16 ANSI colors, mapped directly onto the card's 16-color palette.
- Terminal type: xterm-16color (enables colors in programs like vim). On the connected computer, set TERM=xterm-16color for the serial console.
- UART speeds offered in the setup menu: 9600, 19200, 38400, 57600, 115200 (default), 230400, 460800 and 921600 baud. The higher speeds depend on the FTDI cable or host supporting them.
- Rendering: libvterm reports which cells changed (damage callbacks); the terminal redraws only those cells in the framebuffer, never the whole screen. Scrolling uses the framebuffer scroll method.
- Cursor: green, solid block by default, blinking every half second; the remote program can switch it to underline or bar shapes, as xterm allows. The setup menu has options for the default cursor shape (block or not) and blinking (on or off).
- Text attributes:
  - Inverse: swaps foreground and background colors before drawing.
  - Underline: a row of pixels near the bottom of the cell, in the foreground color.
  - Blink: text alternates between visible and hidden every half second, together with the cursor.
  - Bold: setup-menu option between three styles: bright version of the color; character drawn twice, shifted 1 pixel right; or drawn twice, shifted 1 pixel right and down. Shifted pixels are clipped to the cell.
  - Italic: setup-menu option with three styles: off (drawn normally); halves (bottom half in place, top half shifted 1 pixel right); thirds (bottom third in place, middle third shifted 1 pixel right, top third shifted 2 pixels right). Shifted pixels are clipped to the cell.
  - Strikethrough: a row of pixels across the middle of the cell, in the foreground color (useful e.g. for Markdown).
  - Concealed (hidden) attribute: not supported; ignored.
- Special keys: the terminal maps each USB HID key code (plus modifiers) to a libvterm key and lets libvterm's keyboard input functions generate the xterm-style escape sequence, which is sent over the UART. libvterm also handles modes such as application cursor keys. Printable characters come from the configured keyboard layout.
- Reverse video (DECSCNM, `ESC [?5h` / `ESC [?5l`, which Neovim's visual bell sends 100 ms apart) inverts the pixels like the visual flash, instead of redrawing every cell: the terminal draws pending damage before each `ESC [?5` and drops the whole-screen damage libvterm queues for it.
- Bell: setup-menu option between a visual flash (screen inverted for a fraction of a second) and an audible bell, driven by a microcontroller pin connected to a buzzer. How the buzzer is driven (active buzzer or PWM tone) is an implementation detail, handled by the output module.
- Wide characters (emoji, CJK ideographs) occupy two cells, as libvterm reports; since the fonts are Latin-only, they are drawn as the font's replacement character, keeping both cells so the layout stays aligned.
- Mouse support: when a remote program (vim, htop, tmux) enables xterm mouse reporting, the terminal converts the USB mouse position from pixels to row and column and passes clicks, wheel and motion to libvterm's mouse functions, which generate the escape sequences sent over the UART. libvterm tracks when reporting is enabled or disabled. In terminal mode, the mouse pointer is visible when a mouse is connected and hidden when it is not.
- Resize: a serial line has no out-of-band channel like xterm's pseudo-terminal (where the kernel sends SIGWINCH). When the terminal size changes (font or resolution changed in the setup menu), the card resizes libvterm, clears the screen and sends an unsolicited size report over the UART in xterm's format: `ESC [ 8 ; rows ; cols t`. The same report answers a size query (`ESC [ 18 t`). Without the sharing tool, the user can run `resize` on the remote side.
- Terminal compatibility tests: the first version of the card had many problems with tmux and Neovim, so the automated tests always exercise both. The test harness starts tmux and Neovim in a pseudo-terminal on the PC, connects it to the test emulator's UART, sends scripted keystrokes (split panes, scroll, open files, colors, mouse), captures the framebuffer and compares it with reference images. First tests target the problems seen in version 1: resize, colors, spurious characters appearing on screen, and escape sequences leaking into the text. Tests should include escape sequences split across UART reads and unknown sequences, which must be buffered or ignored, never drawn.
  Implemented in `tests/test_compat.c` (task 9.11): `forkpty` runs tmux (private socket, `tmux.conf` written by the test) or `nvim --clean` with a fixed environment; pty output reaches the card in random 1-24 byte chunks (fixed seed); the card's replies go back through fortuna-term's size filter, so a resize from the setup menu resizes the pty. A second libvterm reads the same stream and its text is scanned for escape fragments (`^[`, `[?1;2c`, `[24;80R`...). VSyncs don't advance, so the pictures are repeatable. Skipped (CTest SKIP) without tmux or nvim; references made with tmux 3.5a and Neovim 0.12.6. Run with `COMPAT_DEBUG=1` to log the bytes both ways.

## Related

- Fonts: [fonts.md](fonts.md); keyboard layouts and key repeat: [input.md](input.md)
- Settings saved by the setup menu: [config-storage.md](config-storage.md)
- Terminal sharing tool: [overview.md § Support tools](../overview.md#support-tools-pc)
