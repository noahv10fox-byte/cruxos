# CruxOS design (Phase 1)

- Architecture: x86_64, freestanding C.
- Bootloader: Limine (BIOS and UEFI).
- Display: Limine framebuffer, 8x16 bitmap font, blue background. Back buffer flushed on every write; the whole grid is redrawn on scroll and clear.
- Cursor: 2 px bar at the left of the active cell, blinking in vga_tick(). Each written cell is redrawn at once, so text is never hidden by the cursor.
- Serial: COM1 115200 8N1, mirrors screen output.
- Keyboard: PS/2 scancode set 1, translated to ASCII; Shift for capitals/symbols. Polled in the main loop (no IDT handler; QEMU stability).
- Prompt: line editor with Backspace, Tab, Escape, Enter, history (up/down).
- Commands: help, about, clear, echo, halt.
- Palette: blue bg, light grey text, light cyan prompt, light green ok, light red error, light blue info.

## Keyboard map (scancode set 1, selected)

- 0x01 Esc, 0x0E Backspace, 0x0F Tab, 0x1C Enter, 0x1D Ctrl, 0x2A/0x36 Shift
- 0x39 Space, 0x3A CapsLock (ignored)
- Letters 0x10-0x32, digits 0x02-0x0B with Shift symbols
- Extended (0xE0 prefix): 0x48 Up, 0x50 Down, 0x4B Left, 0x4D Right

## Future

- Timer (PIT) for timed cursor and scheduling.
- Memory management and paging (Phase 2).
- Telemetry hooks for Luz (defense) and Sombra (attack) profiles.
