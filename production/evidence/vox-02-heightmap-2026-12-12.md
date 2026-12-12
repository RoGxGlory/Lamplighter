# VOX-02 — Heightmap maintenance and spawn scan (2026-12-12)

**Verdict:** PASS for heightmap maintenance on edits, unloaded-column reporting and the spawn
scan start.
**Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, EngineWire MCP.

## Test

1. Started PIE on a fresh save.
2. Read `AWorldGenerator::GetHeightAtVoxel` at the player's column.
3. Placed Stone at the air voxel above the column top with `PlaceBlockAtVoxel`.
4. Read the height again, broke the Stone with `BreakBlockAtVoxel`, read the height again.
5. Queried an unloaded column.
6. Ran `Lamplighter.Voxel.HeightMap` for the edit cases.

## Observed

| Check | Result |
|---|---|
| Player column `(0, 0)` height | 77 |
| Place Stone at Z=78 | `PlaceBlockResult.SUCCESS`; height becomes 78 |
| Break the same Stone | returned block ID 4 (Stone); height returns to 77 |
| Unloaded column | -1 |
| Empty column test | starts at 0 |
| Torch above the top | does not raise the height |
| Removing the top solid | scans down to the next solid |
| Metadata writes/removals | maintain the height |

## Rules

- `AChunkActor::HeightMap` is the highest **solid** block Z per column; non-solid torches never
  raise it.
- `SetBlock` and `SetBlockWithMeta` update the column when a solid is placed above the current
  top or when the top/mid column changes; removals scan down.
- `ApplyPendingData` rebuilds the whole map from generated data with the same solidity rule.
- `AWorldGenerator::GetHeightAtVoxel` converts world coordinates to the chunk column and returns
  -1 for unloaded chunks.
- `UMobSpawnerSystem::FindSpawnSurfaceZ` starts its downward scan at the heightmap value instead
  of `ChunkHeight - 1`, preserving the existing spawnable-floor and two-air-block checks.

## Tests

- `Lamplighter.Voxel.HeightMap`: empty column, solid raise, torch no-raise, below-top no-op,
  top removal, last-solid removal, metadata write/remove, invalid column.
- Full suite after this slice: **75/75**.

## Limitations

- `FChunkData::RebuildHeightMap` (the legacy standalone data struct) still uses the older
  non-air rebuild; `AChunkActor` is the runtime authority and is the path exercised here.
- Heightmaps are not yet persisted separately; they are rebuilt from block data on load.
