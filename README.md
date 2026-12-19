# CruxOS v0.35.0
Freestanding x86_64 OS. Build: make. Run: make run.
Commands: help about version mem fps ticks theme wallpaper ls cat write mkdir rm cd pwd stat cp mv echo net arp ping dns nslookup http tcp scan sniff recon sombra crack sha256 crc32 crypt shadow spoof synflood traceroute ports banner halt linux disk
Phase 26: persistencia real de VFS en disco (disk save/load) + demo/showcase listo. Mission Control, widgets/notificaciones y dock pulidos. Arranque limpio con fondo 02-min-prompt.
Phase 27: fuente 8x16 mas nitida, animaciones mas suaves en ventanas/dock/Mission Control, pulido visual (sombras, bordes, menubar, dock), arranque limpio, fondo 02-min-prompt por defecto.
Phase 28: verificacion de fuente 8x16 conectada en todo el render (vga + desktop), animaciones/transiciones mas suaves (Mission Control, paneles, dock magnification con easing temporal), arranque limpio con fondo 02-min-prompt, smoke test y CI verdes.
Phase18: Linux ELF64 static syscall compatibility layer. Run real Linux static binaries with `linux <path>` (e.g. `linux /linux/hello`, `linux /linux/busybox ls`, `linux /linux/busybox sh -c "echo hola"`). Supports write, read, open, close, mmap, mprotect, brk, clock_gettime, getpid, exit, exit_group, arch_prctl, uname, getcwd, fstat, ioctl/TCGETS, futex, clone. Errors as -errno.

## Linux compatibility
CruxOS can load and run statically linked Linux ELF64 (x86-64) binaries. The loader maps segments at their specified virtual addresses (default base 0x400000), sets up a stack with argv/envp/auxv, and translates Linux x86_64 syscalls (via the `syscall` instruction) into CruxOS kernel functions.

Example:
```
crux> linux /linux/hello
LINUX_HELLO_OK
crux> linux /linux/busybox ls
...
crux> linux /linux/busybox sh -c "echo hola"
hola
```

Notes: Only static binaries are supported (no dynamic linker / PT_INTERP). glibc/musl static builds work best. Busybox static musl is downloaded during build and placed at /linux/busybox.

Phase 29: demo script aligned with real UI flows (terminal, browser Google/Firefox/Tor panel, files, Mission Control F3, notification center F4, desktop switch, dock, Spotlight F2), safe UI polish, and v0.35.0 bumps.
Phase 30: real performance and stability. `perf`/`bench` commands, frame time and input latency in Activity, dirty-flag rendering, time-based render loop. Background 02-min-prompt unchanged.
