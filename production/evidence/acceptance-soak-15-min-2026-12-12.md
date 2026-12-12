# Acceptance soak — 15 minutes standalone (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2. Standalone `-game`, 2560×1440, no VSync.
Command: `Saved/bench/run_1440_soak.bat` (`-VoxelBenchWarmup=10 -VoxelBenchSeconds=900
-VoxelBenchTravelSpeed=600 -VoxelBenchGod -VoxelBenchPose=200,200,7898,0,0`), window kept
foreground for the whole run.

## Result

- **112,822 frames in 900.1 s** (125.3 FPS average).
- avg **7.95 ms**, p50 **7.68**, p95 **9.99**, p99 **11.02**, max 400.00.
- over 16.7 ms: **97 frames (0.1 %)**; over 33.3 ms: **21 (0.0 %)**.
- Travel X 232 → 9871 m (≈9.6 km), Z held at 7898 (fly pass).
- Active chunks 197 → 224; pending generation max **0**; every sampled frame had active chunks.
- No `empty chunk`, fall-through, rescue teleport, `Fatal`, `Exception`, or world-save error in
  the log.

Acceptance thresholds: p95 ≤ 12 ms and p99 ≤ 18 ms → **PASS** (9.99 / 11.02).

## Hitch note

Twelve frames > 100 ms (0.011 %) are capped at 400 ms with game-thread 0.5–0.9 s; those frames
report 0 generated chunks, 0 streaming ms and 0 pending work, so they are not voxel generation or
remesh spikes. The same 400 ms cap appears in the short 400-frame UI baseline runs. They are
isolated engine/focus stalls and do not move p95/p99.

## Save / continue

- The run exits through `EndPlay` → `SaveWorld`; `World.dat` (v5) and `Entities.dat` were written
  at 2026-12-12 23:10:32.
- A follow-up 120-frame continue run loaded the same world with no corruption/fallback message
  and measured avg **8.00 ms**, p95 9.59, p99 9.89, max 10.24 (1280×720, no mobs).

## Scope

This soak validates streaming, memory/VRAM survival, mob activity and frame pacing over a
15-minute flight. It does not replace the manual explore → hide/fight → loot route, which stays
the milestone exit check; the walk collision pass is covered by the earlier 1800-frame
`-VoxelBenchWalk -VoxelBenchJump` run (0 falls, 0 stuck).
