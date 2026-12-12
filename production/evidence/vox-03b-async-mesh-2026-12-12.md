# VOX-03b — Snapshot mesher and async publication (2026-12-12)

**Verdict:** PASS for mesher parity on synthetic chunks and for the opt-in async publication
path (no errors, correct streaming visuals).
**Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, EngineWire MCP.

## Test

1. `Lamplighter.Voxel.MesherParity`: a synthetic chunk with stone/grass/glass/leaves/torch is
   meshed by the legacy actor mesher and by `FVoxelMesher` from `BuildMeshSnapshot`; every
   vertex, triangle, normal, UV, color and tangent count/value is compared.
2. PIE: set `mdw.Voxel.AsyncSnapshotMesh 1` before Play, streamed the spawn region, then
   teleported 52 blocks and streamed again.
3. Read the error log and captured the viewport.

## Observed

| Check | Result |
|---|---|
| Parity test | Success; solid and non-solid buffers identical |
| Async CVar | `mdw.Voxel.AsyncSnapshotMesh = 1` |
| Streaming | no Error lines; chunks generated and meshed |
| Visuals | terrain, grass, trees, AO, leaves and block highlight render correctly |
| FPS during test | ~99–112 FPS in the editor viewport |
| Default | CVar remains **0**; legacy synchronous path is unchanged |

## Implementation

- `FVoxelMesher` is a pure mesher over `FVoxelChunkSnapshot`. It owns the copied legacy meshing
  code (face culling, AO, torch mesh, biome blend, stochastic UVs) and never dereferences an
  `AChunkActor`, `UWorld` or `WorldGenerator`. Lookup tables (textures, transparency, isotropy),
  the 18×18 padded X/Y border and the 17×17 blend weights are captured by
  `AChunkActor::BuildMeshSnapshot`.
- `AChunkActor::ApplyMeshResult` applies a worker result only when its
  `FVoxelChunkSnapshot::DataRevision` matches the live `DataRevision`; stale output is dropped.
- `mdw.Voxel.SnapshotMesher` (default 0) selects the pure mesher synchronously on the Game
  Thread; `mdw.Voxel.AsyncSnapshotMesh` (default 0) launches it on `Async(ThreadPool)` for newly
  generated chunks and publishes on the Game Thread.
- The async result owns only plain `FChunkMeshData`; no actor buffer is written from the worker.

## Limitations

- The async path is opt-in and only covers newly generated chunks; player edits still use the
  synchronous mesher.
- `Async(ThreadPool)` + `TFuture` is the current prototype; ADR-0011's `UE::Tasks`, cooperative
  cancellation, priorities and byte budgets remain VOX-04 work.
- `BuildMeshSnapshot` runs on the Game Thread (border + lookup tables) and needs a benchmark.
- No long soak yet; keep the CVar off until the VoxelBench before/after and a 15-minute PIE run.
- Full suite after this slice: **79/79**.

## Image

![Async snapshot meshing](vox-03b-async-mesh.png)
