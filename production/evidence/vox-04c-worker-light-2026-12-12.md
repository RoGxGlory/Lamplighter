# VOX-04c — Worker-extracted light sources and cached light queries (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **92/92** (3 new light tests).
Standalone fixed pose `(200,200,7898)`, 2560×1440, Performance/TSR 67 %, mobs enabled,
god mode, no background GPU load.

## Problem

`VoxelLightQuery::CalculateLightLevel` (called by the Angel darkness check and the mob spawner)
did two expensive scans per query:

- `IsExposedToSky` walked every block above the voxel with `GetVoxelAt` (a chunk-map lookup per
  block, up to 192 per query).
- `HasNearbyTorch` probed a **cube** of radius 8 with `GetVoxelAt` (~4 913 lookups per query).

`GetPowerLightAt` repeated the same 17³ cube to find powered lamps. With many mobs/Angels this
is pure Game Thread waste, and none of it scales.

## Change

1. **Worker extraction.** `LamplighterLight::ExtractSources` reads an immutable chunk snapshot and
   returns torch/electric-lamp positions in world voxel coordinates. It runs on the snapshot mesh
   worker (`FVoxelMeshResult::LightSources`) and is published by `ApplyMeshResult` only when the
   chunk revision still matches. The synchronous `UpdateMesh` path extracts the same data before
   applying the mesh.
2. **Per-chunk cache.** `AChunkActor::LightSources` holds the sparse list. `UpdateTorchLights`
   iterates it instead of scanning the chunk; `HasLightSourceNear` answers radius queries over the
   list. `GetPowerLightAt` iterates cached lamps in the chunks covering the light cube and checks
   `IsLampPoweredAt` only for those.
3. **Exact sky scan without chunk lookups.** `AChunkActor::IsSkyExposedAbove` scans the column
   directly in `BlockData` (byte reads, no map lookups). `AWorldGenerator::IsVoxelSkyExposed`
   resolves the chunk once. Shafts/overhangs still behave exactly like the old column scan.
4. **Power refresh.** Powered/unpowered lamps already call `RefreshLightSources`; the cached list
   contains the lamp, so the power-state change re-evaluates the pool without a block scan.

## Behavior

- Torches and lamps still light the world through the pooled point lights; lamp power gating and
  intensities are unchanged.
- A lamp that is placed/unpowered updates the pool through the existing refresh path.
- The light query is now proportional to the number of light sources near the voxel, not to the
  volume of the cube.

## Validation

- `Lamplighter.Light.SourceExtraction`: torch/lamp world positions and block ids from a synthetic
  snapshot (negative chunk coordinates included).
- `Lamplighter.Light.SkyExposure`: roof blocks sky, open column/shaft exposes it, a torch does not
  block the column.
- `Lamplighter.Light.CachedSourceQuery`: radius include/exclude and type filtering (torch vs lamp).
- Full suite **92/92**.
- Standalone fixed pose with mobs: **86 mobs initialized**, GT p50 **4.47 ms** / p95 5.43,
  frame p50 7.74 / p95 8.61, one 39 ms load hitch, **0 stuck, 0 falls, 0 missing chunks,
  0 errors**. This is the new mob-enabled reference.

## Remaining light work

- Full light propagation (torch flood fill + skylight columns into caves) is still not a baked
  light map; the renderer keeps the pooled point lights and the mesher keeps its vertex AO.
- A future VOX-06 can store per-voxel block-light values and use this extraction pipeline as the
  seed. No async work touches UObjects.

## Files

- `Source/Lamplighter/Public/World/VoxelLightSources.h`
- `Source/Lamplighter/Private/World/VoxelLightSources.cpp`
- `Source/Lamplighter/Public/ChunkActor.h`, `Private/ChunkActor.cpp`
- `Source/Lamplighter/Public/WorldGenerator.h`, `Private/WorldGenerator.cpp`
- `Source/Lamplighter/Private/World/VoxelLightQuery.cpp`
- `Source/Lamplighter/Private/Tests/VoxelLightSourceTests.cpp`
- CSV: `Saved/Profiling/VoxelBench-1440_mobs-20261212-212246.csv`
