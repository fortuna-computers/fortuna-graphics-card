# System information module (virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [done](../tasks-done.md) section 5.

- Provides the platform-dependent data for the info query, such as total and available memory.
- `sysinfo_memory()` (task 5.3): where the RAM goes (program, stacks, heap, heap in use) for the RAM map. Pico 2: linker symbols (`__end__`, `__HeapLimit`) and `mallinfo()`; emulators: fixed Pico 2-like figures, heap in use not measured (0).

## RAM map (task 5.3)

Ctrl+Shift+F12, in terminal mode, graphics mode or the demo, shows a box in the middle of the screen (276x84, Tiny5 6x9 font) with a bar of the RAM piled by use, not by address: program, stacks, framebuffer, images+fonts (slot arena in use), other heap (heap in use minus framebuffer and arena: libvterm and the rest), then the free memory in black at the end: slots free, free heap; a legend gives each in KB. The figures are taken when it opens and printed on stdout (`memmap:`).

- The pixels under the box (11,592 bytes raw) are saved run-length encoded (PackBits, row by row: a plain screen takes a few hundred bytes, no two neighbors alike up to 11,764) and put back on close; with double buffering it is drawn on the buffer on screen, the back buffer is left alone.
- Any key press closes it; the press is not passed on. While open the card stands still: host commands and UART bytes wait in their queues (busy rises as usual), keys and mouse go nowhere else.
- Works in the demo too: the demo reads the keyboard itself, so it opens the map on that key; the demo is paused while it is open (host bytes are still dropped).
- Code: `src/memmap/`, driven from `src/comm/comm_core.c`.

## Related

- Info query response layout: [protocol.md § Info](../protocol.md#info-0x00)
