# CruxOS design (Phase 3)

- Architecture: x86_64, freestanding C.
- Bootloader: Limine (BIOS and UEFI).
- Display: Limine framebuffer, 8x16 bitmap font, blue background. Back buffer is allocated from the PMM to match the real framebuffer size (not a fixed 8 MB static array). The whole grid is redrawn on scroll and clear.
- Cursor: 2 px bar at the left of the active cell. It blinks from PIT ticks (100 Hz, toggle every 50 ticks) instead of a busy loop counter.
- Serial: COM1 115200 8N1, mirrors screen output.
- Keyboard: PS/2 scancode set 1, translated to ASCII; Shift for capitals/symbols. Polled in the main loop (no IRQ1 handler). Reason: polling is stable in QEMU for this phase. The IDT/PIC are in place, so an IRQ1 handler with a circular buffer can be added later if needed. IRQ1 stays masked to avoid spurious interrupts.
- Prompt: line editor with Backspace, Tab, Escape, Enter, history (up/down).
- Commands: help, about, clear, echo, mem, ticks (uptime), tasks (ps), spawn <name>, halt.

## Interrupts

- IDT: 256 entries loaded with `lidt`. Stubs for exceptions 0-31 and IRQs 32-47. Common handler in C.
- Exceptions: #PF (0x0E) prints "PAGE FAULT" with CR2 and the error code to serial and screen, then halts. #DF (0x08) prints "DOUBLE FAULT" to serial and screen, then halts. Other exceptions print the vector and error code, then halt. No silent triple fault.
- PIC: remapped to vectors 32-47. All IRQs masked except IRQ0 (timer).
- PIT: channel 0, mode 3, 100 Hz. The handler increments a tick counter and sends EOI.

## Memory

- Limine memory map (`limine_memmap_request`) is read at boot.
- PMM: bitmap frame allocator (4 KiB frames). All frames start as used; only usable memmap regions are freed. Covers up to 1 GiB. `mem` reports total/used/free bytes.
- Heap: simple first-fit allocator with split and coalesce over a contiguous PMM region (up to 1 MiB). `kmalloc`/`kfree` are basic.
- Paging: no new page tables yet. The kernel runs on the Limine higher-half mapping (HHDM for physical access). Full paging/virtual memory management is left for a later phase.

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

## Future

- Full paging and virtual memory management (Phase 3b).
- IRQ1 keyboard handler (circular buffer) if needed.
- Preemptive context switching from the timer IRQ (if stability allows).
- Telemetry hooks for Luz (defense) and Sombra (attack) profiles.

## Visual goals (Noah)

- Impressive boot animations with a loading screen.
- Smoother than macOS, with lower RAM use.
- To be done in later phases; this space is reserved for that work.
