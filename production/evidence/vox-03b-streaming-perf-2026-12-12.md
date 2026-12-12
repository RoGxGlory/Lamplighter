# VOX-03b follow-up — streaming performance (2026-12-12)

**Verdict:** PASS. Same route, same settings, same render distance: the async snapshot path
with the streaming fixes cuts p99 from **31.27 ms to 14.90 ms** (-52 %) and the share of frames
above 16.7 ms from **4.6 % to 0.5 %**. `mdw.Voxel.AsyncSnapshotMesh` is now **1 by default**;
`0` remains the synchronous fallback.

**Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, EngineWire MCP, 1600×900 windowed editor,
PIE in editor, editor window foreground (an unfocused window throttles PIE and invalidates the
measurement).

## Protocol

Fixed route: spawn → teleport `(3000,3000)` → `(9000,9000)` → `(-3000,-3000)`, 4 s between
teleports, player in `MOVE_Flying` at a fixed altitude so no teleport can fall through
un-collided terrain. `mdw.Bench.AutoStart 1`, benchmark stopped after the third leg.

Two earlier runs were discarded on purpose:

- a collision-based teleport run fell below the world while async collision cooking was still
  pending (player at z ≈ -192 000 → 3 FPS): fixed by cooking synchronously within one chunk of
  the player;
- an unfocused-editor run reported 333 ms frames: PIE was throttle-limited, not a game cost.

## Results

| Run | CVar | Frames | Avg | p50 | p95 | p99 | Max | >16.7 ms | >33.3 ms |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Legacy synchronous mesher | `AsyncSnapshotMesh 0` | 9970 | 9.86 | 8.59 | 14.89 | 31.27 | 400.00 | 4.6 % | 0.6 % |
| Async + streaming fixes | `AsyncSnapshotMesh 1` | 7186 | 8.76 | 8.33 | 10.17 | 14.90 | 400.00 | 0.5 % | 0.1 % |

CSV: `Saved/Profiling/VoxelBench-cvar-20261212-030744.csv` (legacy) and
`VoxelBench-cvar-20261212-031226.csv` (async). The intermediate async run before the padded
snapshot copy optimization (`VoxelBench-cvar-20261212-030932.csv`) measured p50 10.23,
p95 15.05, p99 19.85 and 3.2 % >16.7 ms, so the snapshot build itself was a measurable part of
the remaining spikes.

The 400 ms max is identical in both runs and comes from the first frames after PIE start
(shader/streaming warm-up), not from chunk work.

## What changed

- `BuildMeshSnapshot` copies the 16×16 interior rows with one `Memcpy` per row and samples only
  the 18×18 X/Y border plus four corners through the world instead of the full
  `18×18×ChunkHeight` volume.
- Texture/transparency/isotropy tables are built once in `AWorldGenerator` and copied per
  snapshot (`GetMeshLookupTables`) instead of re-querying every block ID and face.
- Neighbour remeshes are queued (`PendingNeighborRemeshes`, deduplicated by coord) and drained
  by `ProcessNeighborRemeshes` at ≤ 2 per tick under half `MaxGenerationTimeMs`, instead of
  remeshing inside the generation tick.
- `bLightSourcesDirty` skips the 16×16×Height torch/lamp scan on mesh-only updates; block
  writes and `RefreshLightSources` still force it.
- Completed snapshot meshes publish at most one per frame.
- Collision cooking is synchronous within one chunk of the player and asynchronous beyond
  (`ApplyMeshData(..., bAsyncCook)`); player edits always cook synchronously.
- `mdw.Voxel.AsyncSnapshotMesh` default flipped from 0 to 1.

## Spawn regression check (default path)

Fresh save, default CVars, PIE: player at z ≈ 7898 over terrain height 77, not flying, no Error
lines, **103 FPS / 9.7 ms** in the editor viewport. Capture:
`production/evidence/vox-03b-streaming-perf.png`.

## Limitations

- `Async(ThreadPool)` + `TFuture` is still the prototype; UE::Tasks, cancellation, priorities
  and byte budgets remain VOX-04.
- Chunk generation (`GenerateChunkData`) still runs synchronously on the Game Thread; it is the
  next p99 source and the target of VOX-04a.
- Player-edit remeshes still use the synchronous mesher.
- The 15-minute soak with the async default has not been run yet.

## Tests

- Build `LamplighterEditor` Win64 Development: Succeeded.
- `Automation RunTests Lamplighter`: **79/79 Success** after the final code change.
