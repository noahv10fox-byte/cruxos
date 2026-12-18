# CruxOS Design

v0.20.0. Freestanding x86_64 OS, Limine boot, QEMU target.

## Arch
- Kernel: C + asm, no libc. PMM, heap, IDT, PIT, scheduler, VFS, net (e1000).
- Desktop: framebuffer compositor, windows, dock, menubar, toast.
- Shell: commands listed in README.

## Phase 16 additions
- Visual: easing transitions (open/close/min/restore), resize by right/bottom/corner edges, Alt+Tab/F1 cycle with indicator overlay, clickable desktop icons (Files, Terminal), working Crux dropdown menu (About, open apps, theme, shut down), fading toast, ~30fps render, RAM in Activity and mem.
- Black hat: traceroute (5 hops max, bounded), ports (small range scan summary).
- Limits: traceroute collapses hops under QEMU slirp; ports default range 1-32; no real intermediate-hop ICMP time-exceeded handling.
