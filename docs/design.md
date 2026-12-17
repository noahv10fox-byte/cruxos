# CruxOS design (Phase 4)

- Architecture: x86_64, freestanding C.
- Bootloader: Limine (BIOS and UEFI).
- Display: Limine framebuffer, 8x16 bitmap font, blue background. Back buffer is allocated from the PMM to match the real framebuffer size (not a fixed 8 MB static array). The whole grid is redrawn on scroll and clear.
- Cursor: 2 px bar at the left of the active cell. It blinks from PIT ticks (100 Hz, toggle every 50 ticks) instead of a busy loop counter.
- Serial: COM1 115200 8N1, mirrors screen output.
- Keyboard: PS/2 scancode set 1, translated to ASCII; Shift for capitals/symbols. Polled in the main loop (no IRQ1 handler). Reason: polling is stable in QEMU for this phase. The IDT/PIC are in place, so an IRQ1 handler with a circular buffer can be added later if needed. IRQ1 stays masked to avoid spurious interrupts.
- Prompt: line editor with Backspace, Tab, Escape, Enter, history (up/down).
- Commands: help, about, clear, echo, mem, ticks (uptime), tasks (ps), spawn <name>, vm, vtest, halt.

## Interrupts

- IDT: 256 entries loaded with `lidt`. Stubs for exceptions 0-31 and IRQs 32-47. Common handler in C.
- Exceptions: #PF (0x0E) prints "PAGE FAULT" with CR2 and the error code to serial and screen, then halts. #DF (0x08) prints "DOUBLE FAULT" to serial and screen, then halts. Other exceptions print the vector and error code, then halt. No silent triple fault.
- PIC: remapped to vectors 32-47. All IRQs masked except IRQ0 (timer).
- PIT: channel 0, mode 3, 100 Hz. The handler increments a tick counter and sends EOI.

## Memory

- Limine memory map (`limine_memmap_request`) is read at boot.
- PMM: bitmap frame allocator (4 KiB frames). All frames start as used; only usable memmap regions are freed. Covers up to 1 GiB. `mem` reports total/used/free bytes.
- Heap: simple first-fit allocator with split and coalesce over a contiguous PMM region (up to 1 MiB). `kmalloc`/`kfree` are basic.
- Paging: kernel-owned PML4/PDPT/PD/PT built from PMM frames. The Limine page tables are deep-cloned (including huge-page entries) and CR3 is switched to the new PML4. The higher-half kernel mapping and the HHDM mapping from Limine are preserved by the clone. NXE is enabled in IA32_EFER before switching.
- Framebuffer mapping: the framebuffer virtual range is marked with the PCD bit (uncached) after `vga_init` (`vm_uncache_range`) because it is MMIO. This is best-effort: it works when the framebuffer is mapped with 4 KiB pages; if a 2 MiB/1 GiB huge page covers the range, the current walker does not split it.
- VM API: `vm_map(va, pa, flags)`, `vm_unmap(va)`, `vm_protect(va, flags)`. Flags: `VM_PRESENT`, `VM_WRITE`, `VM_USER`, `VM_UNCACHED` (sets PCD). `vm_protect` sets NX (bit 63) by default when the execute flag (bit 5 in flags) is not set.
- #PF: vector 14 handler prints "PAGE FAULT" with CR2 and the error code to serial and screen, then halts. A controlled test mode (`pf_test_mode`) lets the handler advance RIP by 3 bytes and return so the kernel can continue; `vtest` uses this to trigger a read-only fault without killing the kernel.

## Memory note

The old static back buffer (1920x1080x4 = 8 MB in BSS) was removed. The back buffer is now allocated from the PMM at the real framebuffer size.

## Tasks and scheduler (Phase 3)

- Task structure: id, name, state (READY, RUNNING, BLOCKED, ZOMBIE), tick counter, quantum, saved context (rsp, rip and callee-saved registers), own stack.
- Stacks come from the PMM (4 pages = 16 KiB per task). The boot context is treated as the first task ("shell").
- Context switch is a small assembly routine (`kernel/src/context.S`) that saves/restores the callee-saved registers and rsp/rip.
- Scheduler: round-robin. The PIT tick increments the running task's tick counter and requests a reschedule. Switching happens at safe yield points (cooperative) to keep QEMU stable; tasks call `yield()` in their loops, so no task starves the shell. Preemptive switching from the IRQ frame was avoided because it risks corrupting state on this freestanding kernel.
- Demo tasks: `idle`, `counter-a`, `counter-b` (prints to serial periodically). `spawn <name>` creates another counter task.
- Critical sections use `cli`/`sti` around task list reads and scheduler state.
- Shell commands: `tasks`/`ps` (id, state, ticks, name) and `spawn <name>`.

## Virtual memory map (current)

- `0xffff800000000000` and higher-half: HHDM (Limine mapping, cloned) for physical-memory access via `hhdm + phys`.
- Kernel code/data/BSS: higher-half mapping provided by Limine, preserved by the clone.
- Framebuffer: virtual address provided by Limine (HHDM-mapped when needed), marked uncached (PCD) when mapped by 4 KiB PTEs.
- `0x0000500000000000` (test VA): used by `vtest` only; mapped then unmapped.
- User space (`0x0000000000000000` - lower half): not used yet.


## Userland (Phase 4)

- GDT: kernel-owned GDT with 5 segments + TSS (null, kernel code 0x08, kernel data 0x10, user data 0x18, user code 0x20, TSS 0x28). Loaded with `lgdt`; data segments and CS reloaded; TSS loaded with `ltr`.
- TSS: provides `rsp0` for ring 3 -> ring 0 transitions. `rsp0` is set to a kernel stack before entering user mode.
- Ring 3 entry: `iretq` with user CS (0x23) / SS (0x1B), RFLAGS IF=1, user RIP and user RSP. The kernel return point is saved so `exit` and user faults can return to the shell.
- Syscalls: `int 0x80` (IDT gate 0x80, DPL=3, interrupt gate). Arguments: `rax` = number, `rdi`/`rsi`/`rdx` = args 1-3, return in `rax`.
  - `0` `write(fd, buf, len)`: writes bytes to serial and VGA (fd is accepted, output goes to console). Returns bytes written or -1 for invalid pointer range.
  - `1` `exit(code)`: logs the code and returns control to the kernel shell.
  Unknown syscall numbers return -1 and are logged.
- ELF64 loader: minimal loader for static `ET_EXEC` x86_64 binaries. It maps PT_LOAD segments at their `p_vaddr` with 4 KiB pages from the PMM, copies `p_filesz` bytes, zeroes `p_memsz - p_filesz`, and sets USER (and WRITE when PF_W). Entry is `e_entry`.
- User program: `user/hello.c`, compiled as a static nostdlib ELF64 (`-static -nostdlib -fno-pie -no-pie`) and embedded into the kernel as a byte array (`tools/gen_blob.py` -> `kernel/include/user_hello_blob.h`). It prints `Hello from ring 3` via `write` and then calls `exit`.
- Shell: `user` loads the embedded ELF, maps a 4-page user stack at `0x00007f0000000000`, sets TSS.rsp0, enters ring 3, and reports return.
- Faults from ring 3: #PF and #GP log a clear message (`USER PAGE FAULT` / `USER #GP`) and return to the kernel shell instead of halting the whole system.
- Limits: no per-process address-space switch (user pages live in the kernel PML4), no ELF relocations/dynamic linking, no file-backed loader (embedded blob only), no signals, no preemptive user scheduling, no fork/exec.
## Future

- Per-process address spaces (separate PML4 per process) and CR3 switching.
- File-backed ELF loader (VFS / Limine module).
- fork/exec/wait and process lifecycle.
- Split huge pages when a 4 KiB-granularity protection change is needed (framebuffer/MMIO).
- TLB shootdown strategy when SMP arrives.
- IRQ1 keyboard handler (circular buffer) if needed.
- Preemptive context switching from the timer IRQ (if stability allows).
- Telemetry hooks for Luz (defense) and Sombra (attack) profiles.

## Visual goals (Noah)

- Impressive boot animations with a loading screen.
- Smoother than macOS, with lower RAM use.
- To be done in later phases; this space is reserved for that work.
