# CruxOS design (Phase 5)

## Overview

CruxOS is a small freestanding x86_64 kernel. It boots with Limine (BIOS/UEFI),
prints to serial (COM1) and to a framebuffer console, and runs a small shell.
Phase 5 adds a minimal in-memory filesystem (VFS + ramfs) and file syscalls.

## Boot

- Limine loads the kernel ELF (higher-half, virtual base 0xffffffff80000000).
- The Limine base revision 6 is required.
- Entry point: `kmain` in `kernel/src/main.c`.

## Console

- Serial: COM1, used for input/output and logs (works with `-nographic`).
- VGA/Framebuffer: a simple text console drawn into the Limine framebuffer
  (RGB). It is the real screen output when a window/monitor is present.

## Shell

Line-based shell. It reads from the serial port and from the PS/2 keyboard.
Commands: `help`, `about`, `clear`, `echo`, `mem`, `ticks`, `tasks`, `spawn`,
`vm`, `vtest`, `user`, `ls`, `cat`, `write`, `mkdir`, `rm`, `tree`, `halt`.
`mem` reports PMM and heap usage. `ticks` shows the PIT tick count.
`tasks` lists tasks (id, state, ticks, name). `spawn <name>` creates a demo
task that yields in a loop. `vm` shows CR3, page-table count and mapped pages.
`vtest` maps a page, writes/reads it, unmaps it, then triggers a controlled
read-only page fault and reports recovery.

## Memory (Phase 2)

- PMM: bitmap physical frame allocator (4 KiB frames). Frames are allocated
  from usable Limine memory map regions.
- Heap: simple first-fit free-list allocator (`kmalloc`/`kfree`) over a
  contiguous region mapped in the higher half.
- The HHDM (higher-half direct map) offset from Limine is used to access
  physical memory.

## Interrupts and scheduling (Phase 3)

- IDT: loaded with handlers for CPU exceptions (0-31) and PIC IRQs (32-47).
  Exceptions print a short report (vector and error code) and halt.
- PIC: remapped to vectors 32-47. All IRQs masked except the timer.
- PIT: channel 0, 100 Hz. The handler increments a tick counter and calls the
  scheduler.
- Scheduler: preemptive round-robin. Each task has a kernel stack and a saved
  context (`rsp`). `context_switch` saves/restores callee-saved registers and
  switches stacks. New tasks start via a trampoline that enables interrupts.
- Tasks: states (ready, running, blocked, dead). A simple demo task is created
  at boot to show that switching works. The shell yields when idle.

## Memory management (Phase 4)

- Paging: 4-level x86_64 page tables (PML4). `vm_init` builds a kernel address
  space with the HHDM and the kernel higher-half mapped; it then switches CR3.
- Page fault handler: prints CR2 and the error code. For a controlled test it
  can recover by skipping the faulting instruction; otherwise it halts.
- API: `vm_map`, `vm_unmap`, `vm_protect`, plus `vm_clone` / `vm_switch` helpers
  for per-address-space work.

## User space and system calls (Phase 4)

- GDT/TSS: kernel and user code/data segments plus a TSS with `rsp0` for ring 3
  to ring 0 transitions.
- Syscalls: `int 0x80` handler (DPL=3). ABI: `rax`=number, `rdi`/`rsi`/`rdx`
  args, return in `rax`. `write(fd, buf, len)` writes to the console; `exit(code)`
  returns to the kernel. `open/read/close` are implemented for the VFS (Phase 5).
- ELF64 loader: loads PT_LOAD segments of a small static ELF into user-mapped
  pages (user, writable during load).
- Ring 3: the kernel enters user mode with `iretq` and a per-process user stack.
  The demo user program issues `write` then `exit`; the syscall return path
  resumes the kernel.

## Filesystem (Phase 5)

- VFS: minimal in-memory tree of nodes (file/dir) with path resolution supporting `/` and `..`. Rooted at `/`.
- Ramfs: nodes and file data allocated from the kernel heap (kmalloc); total data capped (64 KiB) and per-file cap (4 KiB). Errors returned cleanly when full or on bad paths.
- Initial tree created at boot: `/etc/motd`, `/etc/version`, `/hello.txt`.
- Shell commands: `ls [path]`, `cat <file>`, `write <file> <text>`, `mkdir <path>`, `rm <path>`, `tree`.
- Syscalls: `open(path, flags)` (0 read, 1 write/create+truncate, 2 read+write), `read(fd, buf, len)`, `write(fd, ...)` (console for fd 1/2, file for file fds), `close(fd)`. fd table of 16 entries; 0/1/2 reserved (stdout/stderr console).
- Limits: no persistence, no permissions, no large files, no directories with many entries beyond linked list, no cwd (paths resolved from root).

## Future (after Phase 5)

- Persistence / disk driver, richer shell, and more syscalls.
- Drivers and more complete userland.

## Limits

- No filesystem persistence, no network, no SMP.
- Cooperative yield in the shell; preemption only on timer ticks.
- Minimal VFS (ramfs only), fixed fd table, small file/total size caps.

## Third-party

- [Limine](https://codeberg.org/Limine/Limine) bootloader (BSD-2-Clause). The
  binary release is downloaded at build time; it is not stored in this repo.
- Limine C headers (`limine.h`) are used under their license.
