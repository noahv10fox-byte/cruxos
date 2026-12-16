# CruxOS

CruxOS is a freestanding x86_64 operating system kernel written in C and a little assembly,
booted with the Limine bootloader and tested under QEMU. This repository holds Phase 0 only:
a minimal kernel that prints `CruxOS` on screen and stays alive.

## Phase plan (one line per phase)

- Phase 0: Bootable kernel that prints "CruxOS" and loops (this release).
- Phase 1: Basic memory management and paging.
- Phase 2: Interrupts, timer and keyboard input.
- Phase 3: Simple process and thread scheduling.
- Phase 4: Virtual filesystem and basic drivers.
- Phase 5: User space and system calls.
- Phase 6: Graphical interface experiments.
- Phase 7: Telemetry in the kernel for the Luz (defense) and Sombra (attack) profiles.

## Requirements

- GNU make
- GCC (host, able to target x86_64)
- curl and tar (to fetch Limine)
- xorriso
- QEMU (`qemu-system-x86_64`) to run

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

## Repository layout

```
boot/        bootloader config and boot assets
kernel/      kernel source, linker scripts, headers
libc/        freestanding C library helpers (future)
user/        user-space programs (future)
gui/         graphical interface (future)
tools/       helper scripts and tools
docs/        design notes
```

## License

See LICENSE if present. CruxOS is an educational project.
