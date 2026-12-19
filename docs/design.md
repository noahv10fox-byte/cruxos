# CruxOS Design

v0.31.0. Freestanding x86_64 OS, Limine boot, QEMU target.

## Arch
- Kernel: C + asm, no libc. PMM, heap, IDT, PIT, scheduler, VFS, net (e1000).
- Desktop: framebuffer compositor, windows, dock, menubar, toast, embedded wallpapers.
- Shell: commands listed in README.

## Phase 18 additions
- Linux compatibility: ELF64 static loader (detects static ELF64, loads at specified vaddr, stack with argv/envp/auxv, brk), Linux x86_64 syscall convention via `syscall` instruction (MSR setup: STAR/LSTAR/SFMASK), dispatch translating Linux syscall numbers to CruxOS functions: write(1), read(0), open(2), close(3), mmap(9), mprotect(10), brk(12), clock_gettime(228), getpid(39), exit(60), exit_group(231), arch_prctl(158), uname(63), getcwd(79), fstat(5), ioctl(16)/TCGETS, futex(202), clone(56). Errors as -errno.
- Shell command: `linux <path>` runs a static Linux ELF64 binary.
- Test binary: user/linux_hello.c compiled with `cc -static -nostdlib` into build/linux_hello, placed at /linux/hello in ISO.
- Busybox static musl downloaded in Makefile from busybox.net, placed at /linux/busybox.

## Phase 26 additions
- Persistence: VFS save/load to ATA disk via `disk save` / `disk load` (sectors 1..64, magic CRUXPSV1).
- Showcase UX: Mission Control, notification center widgets (clock/FPS/RAM/disk), dock running indicators, clean boot on desk 0 with wallpaper 02-min-prompt.
- Demo script: docs/demo.md.

## Phase 27 additions
- Font: sharper 8x16 bitmap font (IBM VGA style) for all UI text, no metric changes.
- Animations: smoother open/close/minimize/restore, dock magnification, Mission Control and workspace transitions.
- Visual polish: consistent shadows/rounded corners, clean menubar and dock, default wallpaper 02-min-prompt, clean boot (no windows on start).

## Phase 17 additions
- Visual: dock magnification with easing and hover labels, window snapping (top maximize, left/right half), animated Crux dropdown menu, finer shadows/rounded corners, time-based render with fps counter, Activity shows fps + PMM/heap RAM, 16 embedded wallpapers (default 02-min-prompt), `wallpaper <n>` and `fps` commands.
- Black hat: `banner <ip> <port>` / `banner show` (bounded TCP read), `sniff save <path>` / `sniff clear` (captures+counters).
- Limits: wallpapers nearest-neighbor scaled; banner reads up to bounded bytes; sniff save writes captured summary to VFS.
