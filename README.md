# CruxOS

CruxOS is a freestanding x86_64 operating system kernel written in C, booted with the
Limine bootloader and run under QEMU. This repository holds up to Phase 4: userland
(ring 3 processes).

Current release: v0.8.0.

## Phase plan (one line per phase)

- Phase 0: Bootable kernel that prints "CruxOS" and loops.
- Phase 1: Text-mode screen, PS/2 keyboard, serial, command prompt (v0.4.0).
- Phase 2: Interrupts (IDT/PIC/PIT), memory management (PMM + heap).
- Phase 3: Tasks, context switch and round-robin scheduler (v0.6.0).
- Phase 3b: Kernel virtual memory, own page tables, map/unmap/protect, #PF handler (v0.7.0).
- Phase 4: User space and system calls (ring 3, ELF loader) (this release).
- Phase 5: User space and system calls.
- Phase 6: Graphical interface experiments.
- Phase 7: Telemetry in the kernel for the Luz (defense) and Sombra (attack) profiles.

## Requirements

- GNU make
- GCC (host, able to target x86_64)
- curl and tar (to fetch Limine)
- xorriso
- QEMU (`qemu-system-x86_64`) to run
- Python 3 (for the headless test script)

On Debian/Ubuntu:

```sh
sudo apt-get install build-essential curl xorriso qemu-system-x86
```

## Build and run

```sh
make        # builds kernel and ISO (cruxos.iso)
make run    # builds and boots in QEMU
make clean  # remove build artifacts
```

## Shell commands

- `help` - list commands
- `about` - CruxOS version and description
- `clear` - clear the screen
- `echo <text>` - print text
- `mem` - show PMM and heap memory usage
- `ticks` (or `uptime`) - show PIT tick count
- `tasks` (or `ps`) - list tasks
- `spawn <name>` - create a demo task
- `vm` - show virtual memory status (CR3, tables, mapped pages)
- `vtest` - test VM map/unmap and controlled read-only #PF
- `user`  - load and run the embedded user-space demo program
- `halt` - power off (QEMU)

Arrow up/down recall history. Backspace edits. Tab inserts spaces. Escape clears the line.

## Repository layout

```
boot/        bootloader config and boot assets
kernel/      kernel source, linker scripts, headers
libc/        freestanding C library helpers (future)
user/        user-space programs (future)
gui/         graphical interface (future)
tools/       helper scripts (QEMU test)
docs/        design notes
```

## Color palette

Background blue (surface), light grey text, light cyan prompt, light green ok,
light red error, light blue info. One monospaced font (8x16 bitmap, VGA ROM style).
