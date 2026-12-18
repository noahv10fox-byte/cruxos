# CruxOS Design

v0.19.0. Freestanding x86_64 OS, Limine boot, QEMU target.

## Arch
- Kernel: C + asm, no libc. PMM, heap, IDT, PIT, scheduler, VFS, net (e1000).
- Desktop: framebuffer compositor, windows, dock, menubar, toast.
- Shell: commands listed in README.

## Phase 15 additions
- Visual: ease-out window anims, resize borders, Alt+Tab/F1 cycle, active window emphasis, desktop gradient, clickable icons, dropdown menu, toast, ~30fps render.
- Black hat: dns/nslookup (UDP DNS 10.0.2.3 bounded), recon (active ARP + banner grab + 20 ports), sniff stats (ARP/IP/ICMP/TCP/UDP/total), http get headers/status, crack (SHA-256 wordlist demo), spoof/synflood shadow-gated bounded.
- Limits: DNS A-only, banner grab best-effort, tiny crack wordlist, simple compositor.
