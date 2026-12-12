# ADR-0039 — Worker-extracted light sources and cached light queries

- **Status:** Accepted (2026-12-12)
- **Deciders:** user, technical director
- **Related:** ADR-0011, VOX-03b, VOX-04a/04b, LIGHT-01
- **Evidence:** `production/evidence/vox-04c-worker-light-2026-12-12.md`

## Context

The Angel darkness check and the mob spawner call `VoxelLightQuery::CalculateLightLevel`. It
scanned the full sky column with one chunk-map lookup per block and probed a 17³ torch cube
(≈4 913 lookups) per query; `GetPowerLightAt` repeated the same cube for lamps. Every query is on
the Game Thread.

## Decision

1. Extract torch and electric-lamp positions from `FVoxelChunkSnapshot` on the snapshot mesh
   worker (`LamplighterLight::ExtractSources`). Positions are world voxel coordinates and travel in
   `FVoxelMeshResult`; `ApplyMeshResult` publishes them only for the matching chunk revision.
2. Cache the sparse list on `AChunkActor::LightSources`; use it for `UpdateTorchLights`, torch
   radius checks and powered-lamp lookups. Queries iterate sources in the chunks covering the
   radius, not the volume.
3. Replace the sky column's per-block `GetVoxelAt` calls with a direct `BlockData` scan
   (`IsSkyExposedAbove`), preserving exact shaft/overhang behavior.
4. Keep the pooled point lights and mesh vertex AO unchanged. This is a query/source cache, not a
   baked light map.

## Alternatives

- **Full voxel light propagation now**: deferred; it needs a light-map storage/format decision
  (VOX-06) and would touch the renderer. The current point-light look is retained.
- **Heightmap-only sky check**: rejected; a vertical shaft or overhang would be misclassified.
- **Keep on-demand scans**: rejected; they are O(volume) per AI/spawn query and do not scale.

## Consequences

- Positive: light queries are proportional to the number of nearby sources; no map lookups in the
  sky column; the source data is produced off the Game Thread with the mesh.
- Negative: a light source placed by a player appears in the cache only when the rebuilt mesh is
  published (one frame on the async path); the sync edit path publishes it immediately.
- Risks: the cache is revision-checked with the mesh; a stale result is rejected. Powered lamps
  are re-evaluated through `RefreshLightSources` on power changes.

## Validation

- `Lamplighter.Light.SourceExtraction`, `.SkyExposure`, `.CachedSourceQuery`; suite 92/92.
- Mob-enabled fixed pose: 86 mobs, GT p50 4.47 ms, 0 stuck/falls/missing/errors.
- Events that change light state (place/remove torch, power a lamp) still go through the existing
  refresh paths; no new UObject access from workers.
