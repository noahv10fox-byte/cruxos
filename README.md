# CruxOS

CruxOS is a small, self-made operating system project written in C and x86_64 assembly.
It is freestanding (no Linux, no libc) and boots on QEMU with the Limine bootloader.

Current release: v0.12.0.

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
- Phase 8: Visual desktop (this release).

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
- `clear` - clear screen
- `echo`  - print text
- `mem`   - show PMM and heap usage
- `ticks` - show PIT tick count
- `tasks` - list tasks (id, state, ticks, name)
- `spawn <name>` - create a demo task
- `vm`    - show virtual memory status (CR3, table count, mapped pages)
- `vtest` - test VM map/unmap and a controlled page fault
- `user`  - load and run the embedded user-space demo program
- `ls [path]` - list directory
- `cat <file>` - print file contents
- `write <file> <text>` - write text to a file
- `mkdir <path>` - create a directory
- `rm <path>` - remove a file or empty directory
- `tree` - show the whole filesystem
- `net` - show link, MAC, IP and packet counters
- `arp` - resolve the gateway and print its MAC
- `ping <ip>` - send ICMP echo and show RTT
- `udp <ip> <port> <text>` - send a UDP datagram
- `events` - show recent telemetry events
- `trace <pid>` - show events for a process
- `log level <n>` - set telemetry detail level (0..3)
- `log save <path>` - dump telemetry to a ramfs file
- `halt`  - stop the system (QEMU exits)

## Project layout

- `kernel/src/`   - C and assembly sources
- `kernel/include/` - headers
- `kernel/linker-scripts/` - linker script
- `docs/`         - design notes
- `limine.conf`   - bootloader config

## Documentation

- [docs/boot.md](docs/boot.md) - how boot works
- [docs/design.md](docs/design.md) - design notes and decisions

## Releases

- v0.5.0 - Phase 1: minimal boot, serial/VGA console, basic shell.
- v0.6.0 - Phase 2: PMM (bitmap) and kernel heap.
- v0.7.0 - Phase 3: IDT, PIT, preemptive scheduler, tasks.
- v0.8.0 - Phase 4: user space (ring 3), syscalls, ELF loader.
- v0.9.0 - Phase 5: VFS + ramfs, file syscalls, shell file commands.
- v0.10.0 - Phase 6: PCI, e1000, ARP, IPv4, ICMP, UDP, network shell commands.
- v0.11.0 - Phase 7: kernel telemetry event bus, `events`/`trace`/`log` commands.

## License

GPL-3.0. See [LICENSE](LICENSE).
