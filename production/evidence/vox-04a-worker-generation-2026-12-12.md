# VOX-04a — Worker terrain generation + load safety (2026-12-12)

Build: `LamplighterEditor` Win64 Development. Engine: UE 5.8.2.
Automation: **86/86** (`Lamplighter.Voxel.TerrainParallelDeterministic` is new).
Runs: standalone `UnrealEditor.exe -game`, 2560×1440, Performance/TSR 67 %, focused window,
no GPU-heavy background app.

## What changed

1. **Worker terrain pass.** `LamplighterTerrain::GenerateChunk` already produced a plain
   `FVoxelTerrainResult` from `FVoxelTerrainSettings`. `AWorldGenerator` now launches it on
   `EAsyncExecution::ThreadPool` (`LaunchAsyncTerrainGeneration`) and publishes on the Game Thread
   (`PublishGeneratedChunk`: trees, village, POI, saved deltas, apply, mesh). No UObject or
   generator pointer crosses the worker.
2. **Nearest-first publication.** Completed results are applied by distance to the player, not by
   completion order. Results whose chunk streamed out are dropped; an invalid result triggers a
   synchronous rebuild of that chunk.
3. **Bounded queue + dedupe.** At most `MaxPendingTerrainGens = 128` worker passes are in flight;
   the generation queue keeps its nearest-first order and retries the rest on the next tick. A
   coord already in flight is never launched twice.
4. **Mesh-job coalescing.** `BeginSnapshotMesh` keeps one job per chunk
   (`PendingSnapshotMeshCoords`); repeated neighbour requests set `DirtySnapshotMeshCoords` and the
   chunk is rebuilt once when the current job lands. Neighbours without published data are skipped:
   their own publication requests the seam remesh. This removed the 680-job pile-up that made the
   first attempt slow.
5. **Dead legacy path removed.** `ProcessCompletedAsyncGens` / `ProcessCompletedAsyncMeshes`
   (`PendingAsyncGens` / `PendingAsyncMeshes`) were never fed after VOX-03b; deleted to leave one
   async pipeline.
6. **Load-safety fixes found by the first run:**
   - persistent mobs activate only after `IsPlayerReleased()`; before that they spawned into
     chunks without collision and stood inside the ground;
   - reactivated records are snapped onto the floor (`PlaceMobOnFloor`) instead of trusting the
     saved transform;
   - the player ignores damage while the loading gate is closed (three Rock Elementals killed the
     frozen pawn during the first 15 s load).

## Load time

| Run | Load (`BeginWorldLoad` → world ready) | Peak `pendingMesh` |
|---|---:|---:|
| Async, before coalescing | 15.2 s | 680 |
| Async + load safety, before coalescing | 15.0 s | 680 |
| Async + coalescing (final) | **8.4–8.6 s** | ~188 |
| Sync fallback (`-ExecCmds="mdw.Voxel.AsyncGeneration 0"`) | 8.5 s | ~149 |

The ring is data-complete at ~3.4 s; the remaining time is mesh publication. `FVoxelMesher`
throughput on the background pool is now the load bottleneck (~30 meshes/s), not terrain.

## Streaming A/B (same build, `-VoxelBenchTravelSpeed=2500`, 600 frames)

| | p50 | p95 | p99 | >16.7 ms | GT p50 | GT p95 | GPU p50 |
|---|---:|---:|---:|---:|---:|---:|---:|
| Sync generation | 7.26 | 18.85 | 22.35 | 9.3 % | 3.32 | 17.74 | 6.69 |
| Worker generation | 7.56 | **16.59** | **19.92** | **5.0 %** | 4.34 | **15.69** | 6.95 |

Both runs: player flies ~122 m through newly streamed chunks. Zero `has no data`, zero
`has no mesh`, zero `worker terrain invalid`, zero `is stuck and failed`.

## Fixed-pose A/B (same build)

| | Frame p50 | GT p50 | GPU p50 |
|---|---:|---:|---:|
| Sync | 7.68 | 3.66 | 6.80 |
| Worker | 7.66 | 3.65 | 6.74 |

Steady state is unchanged (GPU-bound); the gain is in streaming spikes and GT headroom.

## Guardrails

- Synchronous collision cook stays. No async cook on `UProceduralMeshComponent` (Phase B crash).
- `mdw.Voxel.AsyncGeneration` defaults to **1**; `0` remains a tested diagnostic fallback.
- The load trace (`Load trace: … active/data/meshed/genQueue/pendingGen/pendingMesh/…`) logs at
  1 Hz while the gate is closed; it is the evidence source for future load regressions.
- `-VoxelBenchTravelSpeed=<cm/s>` flies the bench pawn forward during recording to exercise
  streaming.

## Files

- `Source/Lamplighter/Public/WorldGenerator.h`, `Private/WorldGenerator.cpp`
- `Source/Lamplighter/Public/VoxelBenchSubsystem.h`, `Private/VoxelBenchSubsystem.cpp`
- `Source/Lamplighter/Private/Tests/VoxelTerrainGenerationTests.cpp`
- `Source/Lamplighter/Private/PlayerVitalSystem.cpp`
- `Source/Lamplighter/Private/World/EntityRecordSubsystem.cpp`
- `Source/Lamplighter/Public/MobSpawnerSystem.h`
- CSV: `Saved/Profiling/VoxelBench-1440-stream-20261212-202410.csv`,
  `VoxelBench-1440-stream-sync-20261212-203135.csv`
