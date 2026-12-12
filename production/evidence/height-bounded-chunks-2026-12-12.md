# Height-bounded chunk work (2026-12-12)

**Verdict:** PASS. This is the safe Phase B slice: chunk generation/meshing/light scans are bounded
by the real solid height. No collision or async-cook change was made.

## Changes

- `FVoxelTerrainGenerator::GenerateChunk` writes only up to `TerrainHeight`; the zero-initialized
  buffer already holds air above it (~60 % fewer column writes at the current 73–82 block terrain).
- `AChunkActor::BuildMeshSnapshot` samples the border and memcpy-copies interior rows only up to
  `max(HeightMap) + 2` instead of `ChunkHeight` (192).
- `AChunkActor::GenerateMeshData` and `FVoxelMesher::Generate` iterate only up to
  `max(HeightMap) + 2`; the +2 margin covers torches/plants above the top solid block.
- `AChunkActor::UpdateTorchLights` scans only up to `max(HeightMap) + 2`.

All loops keep the 192-block storage; this is a traversal optimization, not a world-height change.

## Verification

- Build `LamplighterEditor` Win64 Development: succeeded.
- `Automation RunTests Lamplighter`: **84/84**.
- Focused PIE (editor foreground, verified by window handle):
  - loading screen → world ready in **9.2 s** (78.344 s → 87.540 s in the log);
  - 222 chunks active after load, **0 empty mesh sections**;
  - three teleports (spawn → 3000/3000 → 9000/9000 → -3000/-3000), 214 chunks, **0 empty**;
  - **>2 minutes** of focused PIE: process alive, player at `(-3000,-3000,7898)`, walking;
  - **0 Error**, **0 Chaos**, **0 StateTree** lines.
- No async collision cooking, no async generation, no new crash path.

## Expected impact

The exact per-pass gain was not separately profiled in this slice. The bound removes ~60 % of the
Z iterations in snapshot border sampling, legacy/snapshot meshing, torch scans and terrain writes
(terrain 73–82 vs 192). It is a CPU/memory prerequisite for greedy meshing and section LOD.

## Next

- Re-land worker terrain generation separately behind its CVar, with parity + focused PIE.
- Prototype a dedicated voxel collision path; never retry async cook on
  `UProceduralMeshComponent` (see `phase-b-async-cook-crash-2026-12-12.md`).
- Research and budgets: `production/audits/extreme-optimization-research-2026-12-12.md`.
