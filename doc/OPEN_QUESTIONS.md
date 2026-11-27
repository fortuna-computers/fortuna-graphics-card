# Open questions

- **Transparent text background at 8 bpp.** Text command 0x28 uses background color 255 = transparent, but at 8 bpp 255 is a real color. Provisional: keep 255 = transparent in v1 (4 bpp); decide when 8 bpp is designed (protocol version bump). Lives in: `doc/protocol.md` § Framebuffer drawing (0x28).
