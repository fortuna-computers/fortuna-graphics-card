# System information module (virtual)

Part of the Fortuna requirements; see [overview](../overview.md). Tasks: [done](../tasks-done.md) section 5.

- Provides the platform-dependent data for the info query, such as total and available memory.
- `sysinfo_memory()` (task 5.3): where the RAM goes (program, stacks, heap, heap in use) for the RAM map. Pico 2: linker symbols (`__end__`, `__HeapLimit`) and `mallinfo()`; emulators: fixed Pico 2-like figures, heap in use not measured (0).

## RAM map (task 5.3)

Ctrl+Shift+F12 shows a box in the middle of the screen (280x84, Tiny5 6x9 font) with a bar of the RAM piled by use, not by address: program, stacks, framebuffer, images+fonts (slot arena in use), other heap (heap in use minus framebuffer and arena: libvterm, the demo's buffers, an application's mallocs), then the free memory in black at the end: slots free, free heap. A legend gives each in KB. The figures are taken when it opens and printed on stdout (`memmap:`).

- **Core 1's own**, so it opens whatever runs on Core 0: terminal, graphics commands, the demo, or an application on the card that doesn't use the communication module. The input core catches the key (`src/input/input_core.c` → `memmap_key`).
- **A video overlay** (`src/framebuffer/box_overlay.{h,c}`): the outputs draw it on row copies like the FPS box; the framebuffer is never touched, and Core 0 keeps running and drawing underneath. The picture is kept PackBits-compressed (~3 KB) while open; screenshots don't show it. It stays centred across mode switches.
- **Keys:** any key press closes it. The keys it takes (the opening F12 and the closing press, with their releases) never reach Core 0; everything else does, so modifiers never stick.
- **Figures read from Core 1 safely:** the slot arena publishes its size and bytes in use through atomics (`slot_memory_figures`); on the Pico, `__malloc_lock`/`__malloc_unlock` (defined in `sysinfo_pico2.c`) make `mallinfo` safe while Core 0 mallocs.
- Code: `src/memmap/` (policy: figures, picture, keys), `src/framebuffer/box_overlay.*` (mechanism).

## Related

- Info query response layout: [protocol.md § Info](../protocol.md#info-0x00)
