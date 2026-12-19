# CruxOS Performance (v0.34.0)

Phase 30: real performance and stability, measured inside the OS itself.

## Measurement commands

- `perf` (alias `bench` runs 30 renders): prints a snapshot:
  - `fps:` compositor frames per second (sliding 1s window)
  - `frame:` last frame time in ms (PIT ticks * 10, 100 Hz timer)
  - `input latency:` ms between last keyboard/mouse event and next render
  - `ticks:` PIT ticks since boot
  - `pmm total/used/free:` physical memory in bytes
  - `heap used/total:` kernel heap in bytes
- Activity window shows the same `fps`, `frame`, `input lat` and RAM lines.
- `bench`: renders 30 frames and reports total ticks and ms.

## Render model

- The main loop renders when `desktop_needs_render()` is true OR at least 3 PIT ticks have passed (30 ms cap, ~33 fps upper bound from the 100 Hz timer).
- `desktop_dirty` flag is set by mouse movement/clicks, key presses, terminal output, toasts and window animations. When nothing changes, no repaint happens beyond the 3-tick safety cap.
- Cursor blink phase is tracked; repaint only when the phase changes.

## Numbers

This build was not run in QEMU in this environment, so no live fps/latency numbers were captured here. The values below are design limits, not measurements:

- PIT frequency: 100 Hz, 1 tick = 10 ms.
- Render cap: 3 ticks = 30 ms between forced repaints => upper bound ~33 fps when idle.
- Frame time reported in ms is `ticks * 10`, so one tick of render work = 10 ms.
- Heap and PMM totals depend on the build; `perf` reports them at runtime.

## Before / after (design)

- Before phase 30: every loop iteration repainted the whole desktop on any input; no dirty flag; frame time not reported.
- After phase 30: repaint only when dirty or 3 ticks elapsed; cursor/mouse tracked; frame time and input latency reported via `perf` and Activity.
