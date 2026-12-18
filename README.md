# CruxOS

CruxOS is a small, self-made operating system project written in C and x86_64 assembly.
It is freestanding (no Linux, no libc) and boots on QEMU with the Limine bootloader.

Current release: v0.15.0.

## What this is (and is not)

- A learning OS: simple, readable, and easy to extend.
- Not a Unix clone and not production ready.
- Goal: a real base (boot, memory, interrupts, scheduler, shell) to grow step by step.

## Phases (roadmap)

- Phase 1: Minimal boot (serial + VGA + shell) (v0.5.0).
- Phase 2: Memory management (PMM + heap) (v0.6.0).
- Phase 3: Interrupts and scheduler (IDT, PIT, preemptive multitasking) (v0.7.0).
- Phase 4: User space and system calls (ring 3, ELF loader) (v0.8.0).
- Phase 5: Filesystem (VFS + ramfs) (v0.9.0).
- Phase 6: Network (PCI, e1000, ARP, IPv4, ICMP, UDP) (v0.10.0).
- Phase 7: Kernel telemetry and event bus.
- Phase 8: Visual desktop.
- Phase 9: Light/Dark themes, real PIT, animations and visual polish.
- Phase 10: Visual overhaul (8x16 font, real framebuffer, icons, window controls, animations) (v0.14.0).
- Phase 11: Raw network, sniffer, scan, crypto, shadow toolkit (v0.15.0). Raw Ethernet frames, packet sniffer with hex dump, ARP/TCP SYN scans, ARP poison and SYN flood (shadow mode), TCP connect client, SHA-256/CRC32/RC4 crypto primitives, file encryption in ramfs, Shadow mode toggle.

## Build and run

You need: make, clang (or gcc), ld.lld (or ld), xorriso, curl, git, and qemu-system-x86_64.

```sh
make          # build cruxos.iso
make run      # run in QEMU
make clean    # remove build outputs
```

The Makefile downloads the Limine binary release (v8.x) automatically on first build.

## Shell commands

- help  - list commands
- about - show version and phase
- mem    - PMM/heap usage
- ticks  - PIT tick count
- theme [light|dark] - switch desktop theme

See tools/qemu_test.py for the CI smoke test.
