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

## Deterministic mode and environment incident

The first fixed-pose runs exposed two separate problems:

1. **C: was full.** It had 0.62 GB free; the ZenLocal DDC answered `Insufficient Storage
   (507)` and a standalone launch hung on a black window. The UE `DerivedDataCache` and `Zen`
   folders (5.6 GB, under `%LOCALAPPDATA%\UnrealEngine\Common`) were moved to
   `F:\UE_LocalDDC\` and left as directory junctions on C:. NVIDIA `DXCache` and `GLCache`
   (22.8 GB of regenerable shader cache) were cleared. C: went from 0.62 to 28.3 GB free.
   Benchmarks taken before and after this cleanup are **not comparable**.
2. **Live world variance.** Mobs walking through the camera and the death/respawn loop moved
   the draw count by hundreds. The bench now supports:

   - `-VoxelBenchGod` — player cannot die;
   - `-VoxelBenchPose=X,Y,Z,Yaw,Pitch` — teleport and freeze the pawn (movement mode `None`);
   - `-VoxelBenchNoMobs` — disables the mob spawner and destroys mobs and pickups.

With `God + Pose + NoMobs` the scene is stable:

| Run | Frame p50 | GT p50 | RT p50 | GPU p50 | Draws | Primitives | Chunks |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1 | 8.56 | 4.84 | 8.56 | 7.70 | 609 | 4.32 M | 197 |
| 2 | 8.53 | 4.62 | 8.52 | 7.82 | 621 | 4.40 M | 197 |
| 3 | 7.28 | 4.58 | 7.28 | 6.34 | 617 | 4.39 M | 197 |

Runs 1-2 prove scene determinism. Run 3 is faster with identical geometry, which points to GPU
clock warm-up; A/B tests must therefore be run **in pairs (ABAB)**, never as isolated runs.

The teleport resolves to `(166,466,7798)` instead of the requested `(200,200,7898)` because the
pawn is collision-corrected on arrival; the resolved position is identical on every run, so it
is a valid fixed camera.

## Caveats

- The live world (mob attacks, death/respawn, time of day) moves run-to-run medians by up to
  ~20 %. A deterministic bench pose (fixed location/rotation, no mobs, frozen time) is required
  before judging sub-0.5 ms changes. The shadow A/B is large enough to survive the variance.
- One Lumen-off attempt was invalid: PowerShell dropped the `-ExecCmds` quotes, so the CVars were
  never applied. Use a `.bat` file for any `-ExecCmds` benchmark.
- PIE `stat` captures remain useful for CPU attribution, never for GPU or UI budgets.

## Next

1. Paired ABAB A/B for the remaining candidates (shadows, Lumen, static mobility) on the
   deterministic scene.
2. Decide the quality/perf contract: strict visual parity vs a temporal-upscaling tier.
3. Load/streaming work (worker generation, custom voxel collision) as a separate slice.
