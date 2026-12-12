# Standalone runtime benchmark (2026-12-12)

**Verdict:** the in-editor PIE numbers are **not** a shipping performance oracle. A standalone
`-game` run is now the reference, and it shows the game is render-thread/GPU bound while the
game thread has large headroom.

## Why a new harness

The previous PIE captures measured `Exclusive/GameThread/UI` at 2.7-3.0 ms and Slate prepass at
1.4-1.6 ms. Hiding every game widget only saved ~0.9 ms, and global invalidation did not help:
the editor's own Slate windows are part of the PIE process and were being counted as game UI.
Adding a per-frame runtime recorder removes the editor, MCP, and focus variables.

`UVoxelBenchSubsystem` now records, next to the existing voxel counters:

- `GameThreadMs` (`GGameThreadTime`)
- `RenderThreadMs` (`GRenderThreadTime`)
- `GpuMs` (`RHIGetGPUFrameCycles`)
- `RhiThreadMs` (`GRHIThreadTime`)
- `DrawCalls` (`GNumDrawCallsRHI`)
- `Primitives` (`GNumPrimitivesDrawnRHI`)

and supports an editor-free auto-run:

```text
-game <map> -windowed -ResX=1600 -ResY=900 -NoVSync -NoSplash
-VoxelBench -VoxelBenchWarmup=5 -VoxelBenchFrames=600 -VoxelBenchQuit
```

Warmup starts **after** `IsWorldLoadComplete()`; the recorder writes
`Saved/Profiling/VoxelBench-<label>-<timestamp>.csv` and exits by itself.

## Baseline (standalone, 1600x900, 197 chunks, 580 steady frames)

| Metric | Mean | p50 | p95 | p99 |
|---|---:|---:|---:|---:|
| Frame | 8.19 ms | 8.16 | 9.48 | 10.11 |
| Game thread | 4.52 | 4.42 | 5.41 | 6.08 |
| **Render thread** | **8.18** | **8.15** | 9.50 | 10.13 |
| GPU | 7.48 | 7.46 | 8.51 | 8.89 |
| Draw calls | 500 | 503 | 524 | 529 |
| Primitives | 2.24 M | 2.32 M | 2.49 M | 2.55 M |

~122 FPS with the game thread at 4.5 ms. The render thread matches the frame time, so **GPU/RT
is the limiter**, not gameplay C++.

## Shadow A/B (validated: the log shows `r.ShadowQuality = "0"`)

| Metric | Shadows on | Shadows off | Delta |
|---|---:|---:|---:|
| Frame p50 | 8.16 ms | 7.32 ms | **-0.84** |
| Render thread p50 | 8.15 | 7.30 | -0.85 |
| GPU p50 | 7.46 | 6.82 | -0.64 |
| Draw calls | 503 | 344 | -159 |
| Primitives | 2.32 M | 1.47 M | -0.85 M |

Shadows are ~10 % of the frame. A near-only shadow budget can recover part of this, but any
distance cull changes distant shadows, so it is a quality decision rather than a free win.

## Caveats

- The live world (mob attacks, death/respawn, time of day) moves run-to-run medians by up to
  ~20 %. A deterministic bench pose (fixed location/rotation, no mobs, frozen time) is required
  before judging sub-0.5 ms changes. The shadow A/B is large enough to survive the variance.
- One Lumen-off attempt was invalid: PowerShell dropped the `-ExecCmds` quotes, so the CVars were
  never applied. Use a `.bat` file for any `-ExecCmds` benchmark.
- PIE `stat` captures remain useful for CPU attribution, never for GPU or UI budgets.

## Next

1. Deterministic bench pose and a no-mob switch.
2. Static mobility for chunk meshes (cached draw commands) — visual-neutral, measure RT.
3. Shadow distance budget or an explicit quality option.
4. Load/streaming work (worker generation, custom voxel collision) as a separate slice.
