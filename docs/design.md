# CruxOS design (Phase 9)

Current release: v0.17.0.

## Overview

CruxOS is a small freestanding x86_64 kernel. It boots with Limine (BIOS/UEFI),
prints to serial (COM1) and to a framebuffer console, and runs a small shell.
Phase 6 added a minimal network stack: PCI enumeration, e1000 driver,
Ethernet, ARP, IPv4, ICMP and UDP. Fixed addresses: 10.0.2.15/24,
gateway 10.0.2.2 (QEMU user networking).
Phase 7 adds a kernel telemetry event bus: ordered events with sequence number,
tick, type, pid and payload, a fixed-size ring buffer, configurable detail level,
and shell commands to inspect and save the log.
Phase 9 adds Light/Dark themes, a fixed PIT, real frame animations and visual polish.
Phase 12 adds the Sombra desktop app and more complete black-hat tools with bounded scans.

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
- e1000: init, MAC from RAL/RAH, TX/RX rings (32 descriptors, 2 KiB buffers), polling and IRQ.
- Ethernet/ARP: request/reply, cache of 16 entries. IPv4 checksum validation.
- ICMP: echo request/reply and ping RTT in ticks.
- UDP: ports, checksum optional, queue of 8 datagrams (512 bytes each).

## Telemetry (Phase 7)

- `kernel/src/telemetry.c/.h`: internal event bus.
- Event: sequence number, PIT tick, type, level (0..3), pid, three int64 args, 48-byte data string.
- Fixed ring buffer of 256 events (static BSS, no heap/PMM growth).
- Detail level configurable at runtime (`log level <n>`); default 2.
- Shell: `events`, `trace <pid>`, `log level <n>`, `log save <path>`.

## Desktop (Phase 8)

- Graphical desktop compositor on the Limine framebuffer (back buffer).
- PS/2 mouse driver (IRQ12, 3-byte packets) with a pixel cursor.
- Wallpaper gradient, 26 px menubar, dock with pixel icons and hover enlarge.
- Windows with title bar, close (red) / minimize (yellow) / focus (green) buttons,
  drag, z-order. Apps: Terminal, About CruxOS, Activity (telemetry).
- Boot splash with logo and progress bar.
- Shell stays usable through the Terminal window; commands still print to COM1.

## Desktop (Phase 9)

- PIT fixed: IRQ0 unmasked before `sti`; ticks advance at 100 Hz.
- Themes: `theme light` / `theme dark` switch the palette at runtime (wallpaper,
  menubar, dock, windows, text). Default is dark. Same layout both themes.
- Alpha blending: `vga_blend_px` / `vga_fill_rect_blend` blend a color over the
  back buffer with an 8-bit alpha. Used for soft shadows and splash fade.
- Rounded corners and a resize grip on the bottom-right of each window; drag to resize.
- Animations: boot splash steps wait on PIT ticks then fade into the desktop;
  windows fade in over ~12 frames; dock icons interpolate size on hover.
- Menubar clock updates every second from `pit_ticks()`.
- Dirty regions: `vga_flush_rect` exists for partial flushes; desktop still flushes
  fully per frame for simplicity. RAM: single back buffer; no extra framebuffers.
  Approx. frame rate: desktop renders every 3 PIT ticks (~33 fps) when ticks advance.

## Visual goals (Noah)

- Clean, macOS-like look: rounded windows, soft shadows, top menubar, dock.
- Smooth, low RAM: single back buffer, no extra framebuffers.
- Impressive boot animation with progress.
- Light and Dark themes interchangeable at runtime.

## Future (after Phase 9)

- Persistence / disk driver, richer shell, and more syscalls.
- Userland sockets, DNS, TCP.
- Real IRQ1 keyboard (IRQ-driven with polled fallback).

## Limits

- No filesystem persistence, no SMP, no TCP, no userland sockets.
- Polling plus IRQ notification; no advanced NIC features.
- QEMU user networking only; fixed IP/gateway.
- Cooperative yield in the shell; preemption only on timer ticks.
- Minimal VFS (ramfs only), fixed fd table, small file/total size caps.
- Animations are simple (fade + size interpolation); no GPU.

## Third-party

- [Limine](https://codeberg.org/Limine/Limine) bootloader (BSD-2-Clause). The
  binary release is downloaded at build time; it is not stored in this repo.
- Limine C headers (`limine.h`) are used under their license.

## Desktop (Phase 10)

- 8x16 bitmap font (doubled vertically from the 8x8 glyph set) used for the
  terminal, menubar, windows and boot splash; all ASCII 32-126 render cleanly.
- Real framebuffer: Limine request kept as-is; back buffer stride fixed to the
  framebuffer width in pixels; 24bpp and BGR masks are converted during flush.
- Wallpaper: vertical gradient with dithering, sun/moon, mountains and ground.
- Code-drawn icons: terminal, info, gears, trash, folder in dock and menus.
- Windows: soft multi-layer alpha shadow, rounded corners (integer sqrt),
  1px border, red/yellow/green control buttons (close, minimize, maximize),
  drag, resize grip, open/close scale animation.
- Compositor: single back buffer, full flush per frame; dirty-rect helper
  available for partial updates. Desktop renders every ~3 PIT ticks (~33 fps).
- RAM: one back buffer (width*height*4 bytes) plus a small glyph buffer; no
  extra framebuffers or off-screen surfaces.

## Phase 11: black-hat toolkit inside the kernel

CruxOS v0.15.0 ships an attacker toolkit running in kernel space, behind a
Shadow mode gate. All code is C, freestanding, x86_64.

### Raw network and sniffer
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


## Phase 12 (v0.16.0)

### Sombra desktop app
- New dock icon and a "Sombra" window (app id 4).
- Window shows shadow mode (ON/OFF), sniff enabled state, packet count, last ARP host count/list, and last port-scan result count.
- Window uses the normal window controls: red close, yellow minimize, green maximize, drag and resize.
- The dock indicator reflects shadow mode.

### Visual polish
- Rounded windows, soft shadow layers, cleaner borders.
- Dock hover grow and menu/context menus on the desktop.
- Desktop rendered on a PIT-tick timer (about every 3 ticks) to limit redraw work.
- Light/Dark theme switch keeps the same layout.

### Network tools (black hat)
- `scan arp [baseip]`: bounded sweep of common hosts (polling, no `hlt`, time cap). Results stored for the Sombra window.
- `scan ports <ip> [a-b]`: larger range accepted (capped to 256 ports) with a tick time cap; results stored for the UI.
- `sniff filter <tcp|udp|icmp|ip|clear>`: filter capture by protocol or IP; `sniff dump` shows only matching packets and a clear empty message.
- `tcp <ip> <port> <text>`: SYN connect, send payload (PSH+ACK), wait for response with timeout, report connected RTT and response/timeout.

### Limits
- TCP connect is best-effort (no full TCP stack, no reassembly).
- ARP sweep is bounded (small host list / time cap) to keep QEMU/CI stable.
- Scans and floods remain gated by shadow mode where required.


## Phase 13 (v0.17.0)

### Visual (macOS level)
- Window minimize animates toward the dock; open/close use ease-out scaling.
- Dock icons magnify on hover by distance.
- Top menubar adds more menu items and status icons; clock remains.
- Sombra window lists recent port results.
- Dock indicator for shadow mode is larger and brighter.
- Rounded corners, soft shadows, light/dark theme coherence.

### Sombra
- `sombra status` / `shadow status` prints shadow on/off, sniff, counters, last ARP and port scan counts.
- Port results are shown in the Sombra window.

### Black hat (deeper)
- `sniff save <path>`: writes the capture dump to a VFS file (view with `cat`).
- `http get <ip> <port> <path>`: sends a GET request and prints the first response line or timeout.
- `arp table`: prints the ARP cache.
- All follow the bounded polling pattern (no `hlt`, time caps).


## Phase 14 (v0.18.0)

### Visual (macOS level)
- Window restore animates from the dock back to its place (ease-out).
- Dock has 6 icons including Files; hover magnification remains.
- Top menubar has more working items (About, Terminal, Files, Sombra, Theme) and an advancing clock.
- Files app (app id 5): lists the current VFS directory, navigates directories, previews file content inside the window.
- Light/dark theme coherence maintained.

### Files app
- VFS browser starting at root; click directory to enter, ".." to go up, click file to preview.
- Preview reads file content (bounded) into the window.

### Black hat (deeper)
- `recon <ip>`: ping, ARP cache lookup/resolve, scan of 20 common ports, summary of open/closed/filtered.
- `sniff filter ip <x.x.x.x>` filtering tested in QEMU.
- `spoof arp` and `synflood` bounded tests run inside shadow mode.
- `scan ports <ip> 20-40` tested with a wider range.

### Limits
- Files preview is read-only and bounded (512 bytes).
- Recon scans 20 fixed common ports (not a full 1-65535 sweep).
- TCP/ARP remain best-effort (no full state machine).
