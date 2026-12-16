# CruxOS design (Phase 0)

- Architecture: x86_64, freestanding C with a little assembly.
- Bootloader: Limine (BIOS and UEFI), protocol via embedded requests in the kernel ELF.
- Kernel image: ELF64 linked in the top 2 GiB (`0xffffffff80000000`), with a dedicated `.limine_requests` segment.
- Runtime: QEMU for development and testing; real hardware later.
- Phase 0 only draws "CruxOS" on a framebuffer and loops with a blinking cursor.
- Future: telemetry in the kernel to support two profiles:
  - Luz (defense): track defensive events and hardening signals.
  - Sombra (attack): track offensive/exercise events in a controlled lab.
  Telemetry hooks will be added without breaking the freestanding, minimal core.
