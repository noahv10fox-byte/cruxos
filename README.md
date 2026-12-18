# CruxOS

CruxOS is a small, self-made operating system project written in C and x86_64 assembly.
It is freestanding (no Linux, no libc) and boots on QEMU with the Limine bootloader.

Current release: v0.18.0.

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
- Phase 10: (previous).
- Phase 11: Raw network, sniff/scan/crypto/shadow toolkit (v0.15.0).
- Phase 12: Sombra desktop app, macOS polish, richer scan/sniff/tcp (v0.16.0).
- Phase 13: macOS-level visual polish, Sombra status, deeper black-hat tools (v0.17.0).
- Phase 14: Files app, recon, restore animation, deeper network tests (v0.18.0).

## Build and run

You need: `make`, `clang` (or `gcc`), `ld.lld` (or `ld`), `xorriso`, `curl`, `git`, and `qemu-system-x86_64`.

```sh
make            # build cruxos.iso
make run        # run in QEMU
make clean      # remove build outputs
```

The Makefile downloads the Limine binary release (v8.x) automatically on first build.

## Shell commands

- `help`  - list commands
- `about` - show version and phase
- `mem`   - PMM/heap usage
- `ticks` - PIT tick count
- `theme [light|dark]` - switch desktop theme
- `sniff <on|off|dump|clear|filter ...>` - packet capture
- `scan arp [baseip]` - ARP host scan
- `scan ports <ip> [start-end]` - TCP SYN scan (capped)
- `tcp <ip> <port> <text>` - TCP connect and send
- `shadow <on|off>` - toggle shadow mode

See `tools/qemu_test.py` for the CI smoke test.

## Phase 14 (v0.18.0)

- Desktop: Files app (id 5) lists VFS and previews file content; dock icon; restore animation on window restore; more menubar items; clock advances.
- Black hat: `recon <ip>` (ping, ARP cache, 20 common ports) summary; `sniff filter ip <x>` tested; `spoof arp` and `synflood` bounded tests; `scan ports` range 20-40.
- Version v0.18.0 in about, banner and desktop.

## Phase 11 (v0.15.0)

Black-hat toolkit inside the kernel (Shadow mode gated):
- Raw network: `net_raw_send`, `net_raw_ip_send`.
- Sniffer: `sniff on|off|dump|clear` (64-packet circular buffer, hex+ASCII).
- Scanning: `scan arp`, `scan ports <ip> [a-b]`, `scan udp`, `tcp <ip> <port> <text>`.
- Offensive (shadow mode): `spoof arp`, `synflood`.
- Crypto: `sha256`, `crc32`, `crypt enc|dec <path> <key>` (RC4).
- Toggle: `shadow on|off`.

## Phase 12 (v0.16.0)

- Sombra desktop app: dock icon, draggable/minimizable window with red/yellow/green buttons, shows shadow mode, sniff counters and recent scan results.
- Visual polish: cleaner borders, menu bar, dock hover, desktop render on timer, theme toggle.
- Network tools: `scan arp` bounded sweep, `scan ports` larger range with time cap, `sniff filter <tcp|udp|icmp|ip|clear>`, `tcp` sends payload and reports response/timeout.

## Phase 13 (v0.17.0)

- Visual: macOS-level polish (minimize to dock, ease-out open/close, dock magnification, menubar items, Sombra port list, clearer shadow indicator).
- Sombra: `sombra status` / `shadow status` summary (shadow, sniff, counters, last ARP/port scans).
- Network: `sniff save <path>`, `http get <ip> <port> <path>`, `arp table`.
