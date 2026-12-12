# ADR-0037 — Worker terrain generation with Game-Thread publication

- **Status:** Accepted (2026-12-12)
- **Deciders:** user, technical director
- **Related:** ADR-0011, ADR-0012, VOX-03a/03b, VOX-04a, PERF-01
- **Evidence:** `production/evidence/vox-04a-worker-generation-2026-12-12.md`

## Context

`GenerateChunkData` computed terrain, caves and ores on the Game Thread. With a 197-chunk ring
this produced the initial load spike and every streaming spike (the audit measured generation
p95 ~6 ms on the streaming route and an 8.7 s load). VOX-03a/03b already moved meshing to a pure
snapshot worker.

A first attempt (Phase B) bundled worker generation with asynchronous collision cooking on
`UProceduralMeshComponent`; it crashed in Chaos (`Array index out of bounds`) and was reverted.
That attempt also queued four neighbour remeshes per generated chunk, piling up ~680 mesh jobs,
which is what made chunks appear to stop loading.

## Decision

1. Terrain/caves/ores run on `EAsyncExecution::ThreadPool` over a copied
   `FVoxelTerrainSettings`. The worker writes only `FVoxelTerrainResult`; it never touches a
   UObject, the generator, or the chunk actor.
2. Trees, villages, POIs, saved deltas, `ApplyPendingData` and mesh launch stay on the Game
   Thread in `PublishGeneratedChunk`. Publication is nearest-first by chunk distance.
3. At most 128 worker passes are in flight; the nearest-first `GenerationQueue` keeps unresolved
   coords for the next tick. A stale result (chunk streamed out or replaced) is dropped, and an
   invalid result forces a synchronous rebuild of that chunk.
4. Snapshot mesh jobs are coalesced to one per chunk. A request while a job is in flight marks
   the chunk dirty and triggers exactly one follow-up after publication. Neighbours without
   published data are skipped; their own publication requests the seam remesh.
5. Collision cooking stays synchronous. Enabling async cooking requires VOX-04b's dedicated
   collision representation.
6. The player ignores damage and persistent mobs do not activate until the loading gate releases
   the pawn; restored records are snapped onto the floor.

## Alternatives

- **Keep synchronous generation**: rejected; the spike class remains and blocks the streaming
  budget (GPU frame is ~7 ms, a 6 ms GT generation spike is visible).
- **Re-land Phase B as-is (worker gen + async cook)**: rejected; the Chaos crash is unresolved
  and collision gaps drop pawns/mobs.
- **Always synchronous fallback only**: rejected; one path is easier to validate. The CVar
  remains for diagnosis but the worker path is the default.
- **One dedicated thread per chunk**: rejected; 197 OS threads. The global thread pool bounds
  concurrency.

## Consequences

- Positive: streaming GT p95 17.74 → 15.69 ms, p99 22.35 → 19.92 ms, over-budget frames
  9.3 % → 5.0 % on the fixed flying route. Load 15.2 → 8.5 s once mesh jobs coalesce.
- Negative: publication still copies the full block buffer on the Game Thread; the mesh
  pipeline (~30 chunks/s) is now the load bottleneck. Terrain results hold ~50 KB per in-flight
  chunk (bounded by 128).
- Risks: a worker result can be dropped when the ring moves quickly; the audit/regeneration
  path covers it, and the ring keeps the coordinate queued. Publish order must stay
  deterministic (distance, then queue order).

## Validation

- `Lamplighter.Voxel.TerrainParallelDeterministic`: 16 chunks generated concurrently match the
  synchronous buffers byte for byte.
- Standalone fixed route and flying route, async vs `mdw.Voxel.AsyncGeneration 0`.
- 86/86 automation. Zero missing data/mesh, invalid results or stuck mobs in both routes.
