# CruxOS design (Phase 8)

## Overview

CruxOS is a small freestanding x86_64 kernel. It boots with Limine (BIOS/UEFI),
prints to serial (COM1) and to a framebuffer console, and runs a small shell.
Phase 6 added a minimal network stack: PCI enumeration, e1000 driver,
Ethernet, ARP, IPv4, ICMP and UDP. Fixed addresses: 10.0.2.15/24,
gateway 10.0.2.2 (QEMU user networking).
Phase 7 adds a kernel telemetry event bus: ordered events with sequence number,
tick, type, pid and payload, a fixed-size ring buffer, configurable detail level,
and shell commands to inspect and save the log.

## Boot

Limine loads the kernel ELF at the higher half. `kmain` initializes PMM from
the Limine memmap, creates a heap, sets up IDT/PIC/PIT, paging (4-level),
GDT/TSS, syscalls, and VFS. User mode is entered via `syscall`/`sysret`.

## Shell

Line-based shell. It reads from the serial port and from the PS/2 keyboard.
Commands: `help`, `about`, `clear`, `echo`, `mem`, `ticks`, `tasks`, `spawn`,
`vm`, `vtest`, `user`, `ls`, `cat`, `write`, `mkdir`, `rm`, `tree`,
`net`, `arp`, `ping`, `udp`, `events`, `trace`, `log`, `halt`.
`mem` reports PMM and heap usage. `ticks` shows the PIT tick count.
`tasks` lists tasks (id, state, ticks, name). `spawn <name>` creates a demo
task that yields in a loop. `vm` shows CR3, page-table count and mapped pages.
`vtest` maps a page, writes/reads it, unmaps it and checks a read-only fault.
`user` runs an embedded ELF in ring 3 that calls `write` and `exit`.
`net` shows link, MAC, IP and packet counters.
`arp` resolves the gateway and prints its MAC.
`ping <ip>` sends ICMP echo and prints RTT.
`udp <ip> <port> <text>` sends a UDP datagram.

## Memory

- PMM: bitmap over Limine memmap, up to 1 GiB, 4 KiB frames.
- Heap: simple first-fit allocator over 256 contiguous frames.
- VM: 4-level paging, kernel higher half, HHDM for physical access.
- User programs get their own page tables cloned from the kernel's.

## Interrupts and scheduling

- IDT with 48 gates (exceptions + IRQs 0-15).
- PIC remapped to vectors 32-47; timer on IRQ0, keyboard on IRQ1, NIC on its IRQ.
- PIT at 100 Hz drives preemptive round-robin scheduling (time slice).
- Syscalls use `syscall`/`sysret` with a kernel stack per task.

## Filesystem

- Minimal VFS with a ramfs backend.
- Nodes: file or directory, linked list per directory.
- Syscalls: `open(path, flags)` (0 read, 1 write/create+truncate, 2 read+write), `read(fd, buf, len)`, `write(fd, ...)` (console for fd 1/2, file for file fds), `close(fd)`. fd table of 16 entries; 0/1/2 reserved (stdout/stderr console).
- Limits: no persistence, no permissions, no large files, no directories with many entries beyond linked list, no cwd (paths resolved from root).

## Network (Phase 6)

- PCI: legacy mechanism (0xCF8/0xCFC), device search and BAR sizing.
- e1000: init, MAC from RAL/RAH, TX/RX rings (32 descriptors, 2 KiB buffers), polling and IRQ (PIC unmasked). MMIO BAR0 mapped uncached at fixed VA.
- Ethernet/ARP: request/reply, cache of 16 entries. IPv4 checksum validation.
- ICMP: echo request/reply and ping RTT in ticks.
- UDP: ports, checksum optional, queue of 8 datagrams (512 bytes each).
- Shell: `net`, `arp`, `ping <ip>`, `udp <ip> <port> <text>`.
- Bad packets or bad checksums are discarded. Without a NIC the kernel boots and `net` reports no NIC.
- Kernel API: `net_init`, `net_poll`, `net_ping`, `net_udp_send`, `net_udp_recv`, `net_arp_resolve`. No userland socket syscalls yet.


## Telemetry (Phase 7)

- `kernel/src/telemetry.c/.h`: internal event bus.
- Event: sequence number, PIT tick, type, level (0..3), pid, three int64 args, 48-byte data string.
- Fixed ring buffer of 256 events (static BSS, no heap/PMM growth).
- Detail level configurable at runtime (`log level <n>`); default 2. Events above the level are dropped.
- Event types: BOOT, CMD, TASK_CREATE, TASK_EXIT, TASK_DEAD, SYSCALL, FILE_OPEN/READ/WRITE/REMOVE, NET_RX/TX/ARP/PING/UDP.
- Emitters: task creation/exit, every syscall, file open/read/write/remove, network ARP/ICMP/UDP send and receive, boot and shell commands.
- Shell: `events` (last 32), `trace <pid>` (timeline for a pid), `log level <n>`, `log save <path>` (dump to ramfs).
- `telemetry_save` writes a text dump (one event per line) to a ramfs file.
- Extending: add an enum value, a name in `telemetry_type_name`, a level in the emitter call, and emit from the relevant code path. No buffer size change needed unless volume grows.

## Desktop (Phase 8)

- Graphical desktop compositor on the Limine framebuffer (back buffer).
- PS/2 mouse driver (IRQ12, 3-byte packets) with a pixel cursor.
- Wallpaper gradient, 26 px menubar, dock with pixel icons and hover enlarge.
- Windows with title bar, close (red) / minimize (yellow) / focus (green) buttons,
  drag, z-order. Apps: Terminal, About CruxOS, Activity (telemetry).
- Boot splash with logo and progress bar, ~150-250 ms transitions.
- Shell stays usable through the Terminal window; commands still print to COM1.

## Visual goals (Noah)

- Clean, macOS-like look: rounded windows, soft shadows, top menubar, dock.
- Smooth, low RAM: single back buffer, no extra framebuffers.
- Impressive boot animation with progress.

## Future (after Phase 8)

- Persistence / disk driver, richer shell, and more syscalls.
- Userland sockets, DNS, TCP.
- Real IRQ1 keyboard (still polled fallback in Phase 8).

## Limits

- No filesystem persistence, no SMP, no TCP, no userland sockets.
- Polling plus IRQ notification; no advanced NIC features.
- QEMU user networking only; fixed IP/gateway.
- Cooperative yield in the shell; preemption only on timer ticks.
- Minimal VFS (ramfs only), fixed fd table, small file/total size caps.

## Third-party

- [Limine](https://codeberg.org/Limine/Limine) bootloader (BSD-2-Clause). The
  binary release is downloaded at build time; it is not stored in this repo.
- Limine C headers (`limine.h`) are used under their license.
