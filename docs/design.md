# CruxOS design (Phase 9)

Current release: v0.15.0.

## Overview

CruxOS is a small freestanding x86_64 kernel. It boots with Limine (BIOS/UEFH),
prints to serial (COM1) and to a framebuffer console, and runs a small shell.
Phase 6 added a minimal network stack: PCI enumeration, e1000 driver,
Ethernet, ARP, IPv4, ICMP and UDP. Fixed addresses: 10.0.2.15/24,
gateway 10.0.2.2 (QEMU user networking).
Phase 7 adds a kernel telemetry event bus: ordered events with sequence number,
tick, type, pid and payload, a fixed-size ring buffer, configurable detail level,
and shell commands to inspect and save the log.
Phase 9 adds Light/Dark themes, a fixed PIT, real frame animations and visual polish.

## Boot

Limine loads the kernel ELF at the higher half. `kmain` initializes PMM from
the Limine memmap, creates a heap, sets up IDT/PIC/PIT, paging (4-level),
GDT/TSS, syscalls, and VFS. User mode is entered via `syscall`/`sysret`.

## Shell

Line-based shell. It reads from the serial port and from the PS/2 keyboard.
Commands: `help`, `about`, `clear`, `echo`, `mem`, `ticks`, `tasks`, `spawn`,
`vm`, `vtest`, `user`, `ls`, `cat`, `write`, `mkdir`, `rm`, `tree`,
`net`, `arp`, `ping`, `udp`, `events`, `trace`, `log`, `theme [light|dark]`, `halt`.
`mem` reports PMM and heap usage. `ticks` shows the PIT tick count.
`tasks` lists tasks (id, state, ticks, name). `spawn <name>` creates a demo
task that yields in a loop. `vm` shows CR3, page-table count and mapped pages.
`vtest` maps a page, writes/reads it, unmaps it and checks a read-only fault.
`user` runs an embedded ELF in ring 3 that calls `write` and `exit`.
`net` shows link, MAC, IP and packet counters.
`arp` resolves the gateway and prints its MAC.
`ping <ip>` sends ICMP echo and prints RTT.
`udp <ip> <port> <text>` sends a UDP datagram.
`theme light|dark` switches the desktop palette at runtime.

## Memory

- PMM: bitmap over Limine memmap, up to 1 GiB, 4 KiB frames.
- Heap: simple first-fit allocator over 256 contiguous frames.
- VM: 4-level paging, kernel higher half, HHDM for physical access.
- User programs get their own page tables cloned from the kernel's.
- Desktop uses a single back buffer allocated from PMM at framebuffer size.

## Interrupts and scheduling

- IDT with 48 gates (exceptions + IRQs 0-15).
- PIC remapped to vectors 32-47; timer on IRQ0, keyboard on IRQ1, NIC on its IRQ.
- PIT at 100 Hz drives preemptive round-robin scheduling (time slice).
- IRQ0 is unmasked before `sti` so ticks advance (was masked in Phase 8).
- Syscalls use `syscall`/`sysret` with a kernel stack per task.

## Filesystem

- Minimal VFS with a ramfs backend.
- Nodes: file or directory, linked list per directory.
- Limits: no persistence, no permissions, no large files.

## Network (Phase 6)

- PCI: legacy mechanism (0xCF8/0xCFC), device search and BAR sizing.
- e1000: init, MAC from RAL/RAH, TX/RX rings (32 descriphers), CDR interrupts.
- ARP cache: 16 entries, timeout based on PIT ticks.
- IPv4, ICMP echo/reply, UDP send/receive.
- No TCP yet (Phase 11 adds client/scan only).

## Phase 11: black-hat toolkit inside the kernel

CuxOS v0.15.0 ships an attacker toolkit running in kernel space, behind a
Shadow mode gate. All code is C, freestanding, x86_64.

### Raw network and sniffer
- `net_raw_send`, `crypto_encrypt_file`... (no).
- `net_raw_send`, `net_raw_ip_send` build and send Ethernet/IP frames by hand.
- `sniff on|off|dump|clear`: circular buffer of 64 captured packets with tick
timestamp, src/dst MAC, IP, ports, protocol, length and a hex+ASCII dump.
- Captured from `net_poll()` for every received frame.

### Scanning
- `scan arp [base]`: ARP sweep of a /24, prints responding hosts and MACs.
- `scan ports <ip> [start-end]`: TCP SYN scan with real SYN/SYN-ACK/RST and
  per-port RTT in PIT ticks; up to 64 ports per run.
- `scan udp <ip> <port>`: UDP probe.
- `tcp <ip> <port> <text>`: client connect and send.

### Offensive tools (Shadow mode only)
- `shadow on|off` toggles Shadow mode.
- `spoof arp <target> <spoofed> <count>`: sends forged ARP replies.
- `synflood <ip> <port> <count>`: limited SYN flood (max 500), with pacing.

### Crypto
- `sha256 <text>`, `crc32 <text>`.
- `crypt enc|dec <path> <key>`: RC4 stream cipher on a ramfs file (symmetric).
- Verified with the SHA-256 vector for "abc".

### Limits
- No TLS, no real TCP connection state machine (SYN scan only).
- Offensive tools require Shadow mode; disabled by default.
- Sniffer captures received frames only.
- Scan timeouts are short; slow hosts may be missed.
