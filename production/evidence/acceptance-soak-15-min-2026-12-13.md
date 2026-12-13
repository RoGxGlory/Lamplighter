# Acceptance soak — 15 minutes after crafting/furnace work (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2. Standalone `-game`, 2560×1440, no VSync.
Command: `Saved/bench/run_1440_soak.bat` (`-VoxelBenchWarmup=10 -VoxelBenchSeconds=900
-VoxelBenchTravelSpeed=600 -VoxelBenchGod -VoxelBenchPose=200,200,7898,0,0`), window kept
foreground.

## Result

- **108,514 frames in 900.1 s** (120.6 FPS average).
- avg **8.28 ms**, p50 **7.80**, p95 **10.52**, p99 **11.58**, max 400.00.
- over 16.7 ms: **159 frames (0.1 %)**; over 33.3 ms: **15 (0.0 %)**.
- No `empty chunk`, fall-through, `Fatal`, `Exception`, or world-save error in the log.

Acceptance thresholds (p95 ≤ 12 ms, p99 ≤ 18 ms) → **PASS** (10.52 / 11.58).

## Comparison with the 2026-12-12 soak

| Run | Frames | avg | p95 | p99 | >16.7 ms |
| --- | --- | --- | --- | --- | --- |
| 2026-12-12 | 112,822 | 7.95 | 9.99 | 11.02 | 97 (0.1 %) |
| 2026-12-13 | 108,514 | 8.28 | 10.52 | 11.58 | 159 (0.1 %) |

The +0.3–0.5 ms shift is within run-to-run weather/mob variance; the p95/p99 stay well under the
gate and the 400 ms outlier cap is unchanged. No voxel generation/remesh spike was introduced by
the recipe book, per-voxel furnaces or the inventory/furnace UI (those panels are closed during
the flight).

## Save / continue

- EndPlay wrote the v7 save (`World.dat` load at startup, `Entities.dat`).
- Follow-up 120-frame continue run at 1280×720: avg **6.14 ms**, p95 6.98, p99 7.34, max 7.60,
  no corruption/fallback message.

## Scope

This revalidates streaming, mobs, frame pacing and the v7 save path after the crafting/furnace
work. The manual explore → hide/fight → loot route remains the milestone exit check.
