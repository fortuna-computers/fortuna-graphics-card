# Performance: the frame budget

Measured figures for hosts planning a frame (Ace of Clubs' game library quotes them). Measured on the Pico 2 (task 13.11, 2026-12-13) with `make BENCH=1 flash` in `platforms/pico2/` and `make log BENCH=1` (`platforms/pico2/bench.c`): the card's own drawing, through the real command dispatcher (`comm_local_send`, so parsing included, the SPI link not), on core 0 at 201.6 MHz while core 1 sends 640x480 VGA. Each figure is an average over 20–200 runs; runs agree within 3%. Re-run the benchmark after changes to the drawing code and update this page.

## Drawing (Pico 2)

| Work | Time |
| --- | --- |
| Clear 320x240 at 4 bpp (0x20; graphics mode, or a window's back buffer) | 0.27 ms |
| 16x16 transparent image sub-region (0x2A, bit 4; 60% of its pixels drawn, scattered, odd and even x) | 46 µs each |
| 50 of them | 2.3 ms |
| 100 of them | 4.6 ms |
| 200 of them | 9.2 ms |
| Swap window (0x9C), 320x240 client area at an even screen x: flip and copy to the screen | 0.36 ms |
| The same at an odd screen x (every byte shifted by half a byte) | 1.76 ms |
| Scroll 320x240 up 1 row (0x2E, graphics mode) | 0.16 ms |
| Scroll a 320x240 back buffer up 1 row (GUI mode) | 0.40 ms |
| Scroll 320x240 left 2 pixels / left 1 pixel | 1.16 ms / 2.65 ms |

A 60 Hz frame is 16.7 ms. A double-buffered 320x240 game window that clears, draws 100 sprites and swaps uses about 0.27 + 4.6 + 0.36 = 5.2 ms of it on the card. The swap's copy starts at the VSync, in the vertical blanking (1.4 ms at 640x480), and copies a row in 1.5–7.4 µs while the video takes 31.8 µs per line, so it never tears.

## SPI link

At the advertised clock (1200 kHz, the info query's maximum SPI clock): 1 200 000 / 8 / 60 = **2500 bytes per 60 Hz frame** (computed, not measured: the bench Pi has no SPI host on the combined board). A 0x2A sub-region command is 16 bytes, clear 2, swap window 3, so a frame carries at most about 155 sprites at 60 fps; the link, not the card's drawing (about 350 sprites in a frame), is the limit. Uploads (0x10) go between frames, or cost the frames they take.

Widget outlines (protocol version 8): a focus ring sent as a pixel list (0x22, 4 bytes a dot) is about 880 bytes for a typical button, a third of a frame's link (5.9 ms at 1.2 MHz); the dotted rectangle (0x30) is 10 bytes. A bevel as four lines (0x24) is 40 bytes; as 0x31, 11. On the card they cost what the pixels cost: a ring draws half the pixels of its outline one at a time (no whole-byte spans), the bevel the same as an outlined rectangle (0x27).
