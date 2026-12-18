# CruxOS Design

v0.21.0. Freestanding x86_64 OS, Limine boot, QEMU target.

## Arch
- Kernel: C + asm, no libc. PMM, heap, IDT, PIT, scheduler, VFS, net (e1000).
- Desktop: framebuffer compositor, windows, dock, menubar, toast, embedded wallpapers.
- Shell: commands listed in README.

## Phase 17 additions
- Visual: dock magnification with easing and hover labels, window snapping (top maximize, left/right half), animated Crux dropdown menu, finer shadows/rounded corners, time-based render with fps counter, Activity shows fps + PMM/heap RAM, 16 embedded wallpapers (default 02-min-prompt), `wallpaper <n>` and `fps` commands.
- Black hat: `banner <ip> <port>` / `banner show` (bounded TCP read), `sniff save <path>` / `sniff clear` (captures+counters).
- Limits: wallpapers nearest-neighbor scaled; banner reads up to bounded bytes; sniff save writes captured summary to VFS.
