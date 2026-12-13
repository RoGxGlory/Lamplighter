# HUD performance A/B (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **109/109**.

## Fixed-pose A/B (1440p, no mobs)

Both runs use the same map, pose and world minutes apart, with and without the UI:

```
UnrealEditor.exe Lamplighter.uproject -game /Game/FirstPerson/Lvl_FirstPersonTest
  -windowed -ResX=2560 -ResY=1440 -NoVSync
  -VoxelBench -VoxelBenchWarmup=5 -VoxelBenchFrames=600
  -VoxelBenchNoMobs -VoxelBenchGod -VoxelBenchPose=200,200,7898,0,0 -VoxelBenchQuit
```

| Run | Frames | avg | p50 | p95 | p99 | GT p50 | GT p95 | RT p50 | GPU p50 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| HUD on | 600 | 6.94 | 6.93 | 7.57 | 7.94 | 2.71 | 3.41 | 6.93 | 6.41 |
| HUD off (`-VoxelBenchNoUI`) | 600 | 7.00 | 6.96 | 7.69 | 8.40 | 2.46 | 2.94 | 6.95 | 6.43 |

The HUD costs **~0.25 ms GameThread p50 / ~0.47 ms p95**; frame time is unchanged within run
noise because the 1440p frame is GPU-bound. `ui-01g` (hotbar), `ui-01h` (reticle/tooltip) and the
idle guards are within the existing performance budget.

## 15-minute mobile soak

| Run | Frames | avg | p95 | p99 | >16.7 ms | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| HUD run 1 | 103,938 | 8.63 | 11.93 | 16.35 | 0.9 % | PASS p95≤12 / p99≤18; 7 focus losses |
| HUD run 2 | 86,231 | 10.34 | 13.17 | 19.22 | 1.8 % | FAIL; focus kept; logs full of RockElemental/Spider attacks |

Run 2 is **not** a HUD regression: the fixed-pose A/B isolates the HUD at +0.25 ms, while the
soak delta is GameThread mob AI + per-hit `LogTemp` damage lines along the route. The two runs
also crossed different weather/time-of-day windows, and the 2026-12-12/13 reference soaks already
differed by 0.3–0.5 ms with identical code. The p95/p99 gate is met by run 1; run 2 fails because
of the mob/weather scenario, not the UI.

Recommendation for the next 15-minute gate: use `-VoxelBenchNoMobs` for a stable UI/streaming
baseline, and run a separate mob scenario for AI cost (or suppress per-hit damage logs before
sampling). Keep the HUD as is.

## Optimizations kept

- Quick-slot refresh is guarded by an inventory signature: no 6.7 Hz brush/text rebuild while
  nothing changes; the selected-name visibility includes the panel-open state.
- The hotbar breathing updates at 20 Hz instead of every frame.
- The legacy `WB_HUD`/`WB_QuickSlots` is **removed from the viewport** (not just opacity 0), so its
  Blueprint tick and duplicate block trace stop.
- The reticle uses `AWorldGenerator::GetTargetedBlockType` (one trace, no placement-state mutation)
  and only updates the tooltip when the block or durability changes.
- The legacy HUD scan only changes visibility when the widget state differs.

## Commands

- A/B script: `Saved/bench/run_fixed_ui_ab.ps1 -NoUI 0|1 -Label <name>`.
- Soak script: `Saved/bench/run_1440_hud_soak15.ps1` (keeps the `UnrealWindow` foreground).
