# VOX-03a — Immutable chunk snapshots and stale rejection (2026-12-12)

**Verdict:** PASS for snapshot immutability, revision advancement and stale-result rejection.
**Environment:** UE 5.8.2 automation (`Lamplighter.Voxel.SnapshotRevision`); data-only slice, no
PIE required.

## Test

1. Spawned two `AChunkActor`s in a test world and initialized them at `(0,0)`, height 32.
2. Wrote Stone at `(1,1,5)` on the source and captured a `FVoxelChunkSnapshot`.
3. Verified the snapshot block/height/revision, then wrote Stone at `(1,1,6)` on the source and
   re-read the snapshot.
4. Applied the snapshot to the target; verified blocks/height/revision.
5. Wrote a newer block on the target and re-applied the older snapshot.
6. Published generated data through `SetBlockGenerated` + `ApplyPendingData`.
7. Tried a snapshot whose `Coord` did not match the target.

## Observed

| Check | Result |
|---|---|
| One `SetBlock` | revision 1 |
| Snapshot | valid, revision 1, sees Stone at `(1,1,5)`, height 5 |
| Source write after capture | snapshot still sees air at `(1,1,6)`; source revision 2 |
| Apply to fresh chunk | blocks/height/revision restored |
| Target newer write | target revision 2 |
| Re-apply older snapshot | rejected; target revision and newer block unchanged |
| Generated apply | revision advances; generated block published |
| Wrong chunk coordinate | rejected |

## Implementation

- `FVoxelChunkSnapshot` owns blocks, heightmap, metadata, coord/height/scale, modified flag and
  `DataRevision`; no UObject reference.
- `AChunkActor::CaptureSnapshot` copies the authoritative data on the Game Thread.
- `AChunkActor::ApplySnapshot` validates dimensions/coord, rejects older revisions, copies the
  data and clears a pending generation buffer on success.
- `DataRevision` advances on `SetBlock`, `SetBlockWithMeta` and `ApplyPendingData`.

## Limitations

- This package establishes ownership and revisioning only; meshing and terrain generation still
  run on the Game Thread.
- VOX-03b must move meshing over the snapshot; VOX-04 then moves generation and adds cancellation.
- No benchmark yet; `VoxelBench` before/after belongs to VOX-04.
- Full suite after this slice: **78/78**.
