# CruxOS Performance (v0.35.0)

Phase 30 added measurement (`perf`/`bench`, dirty flag, frame time, input latency).
Phase 31 raised the timer frequency so the desktop can reach ~120 fps when moving.

## Measurement commands

- `perf` (alias `bench` runs 30 renders): prints a snapshot:
  - `fps:` compositor frames per second (sliding 1s window)
  - `frame:` last frame time in ms (PIT ticks, 1 tick = 1 ms at 1000 Hz)
  - `input latency:` ms between last keyboard/mouse event and next render
  - `ticks:` PIT ticks since boot
  - `pit rate:` real PIT frequency in Hz
  - `pmm total/used/free:` physical memory in bytes
  - `heap used/total:` kernel heap in bytes
- Activity window shows the same `fps`, `frame`, `input lat` and RAM lines.
- `bench`: renders 30 frames and reports total ticks and ms.

## Render model

- PIT runs at 1000 Hz (1 tick = 1 ms) in this build.
- The main loop renders when `desktop_needs_render()` is true OR at least 8 PIT ticks have passed (8 ms cap, ~125 fps upper bound).
- `desktop_dirty` flag is set by mouse movement/clicks, key presses, terminal output, toasts and window animations. When nothing changes, no repaint happens beyond the 8-tick safety cap.
- Cursor blink phase is tracked; repaint only when the phase changes.

## Numbers

This build was not run in QEMU in this environment, so no live fps/latency numbers were captured here. The values below are design limits, not measurements:

- PIT frequency: 1000 Hz, 1 tick = 1 ms.
- Render cap: 8 ticks = 8 ms between forced repaints => upper bound ~125 fps when moving.
- Frame time reported in ms is `ticks * 1`, so one tick of render work = 1 ms.
- Heap and PMM totals depend on the build; `perf` reports them at runtime.

## Before / after (design)

- Phase 30 before: every loop iteration repainted the whole desktop on any input; no dirty flag; frame time not reported; 100 Hz timer capped render at ~33 fps.
- Phase 30 after: repaint only when dirty or 3 ticks elapsed; cursor/mouse tracked; frame time and input latency reported via `perf` and Activity.
- Phase 31: PIT raised to 1000 Hz; render cap lowered to 8 ms (~125 fps); tick-based timeouts and delays scaled by 10 so network, disk and animations keep their timing; `perf` now reports the real PIT rate.
