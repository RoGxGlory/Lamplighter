# VOX-04b — Dedicated greedy collision mesh (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **89/89** (3 new collision tests).
Runs: standalone `-game`, 2560×1440, Performance/TSR 67 %, focused, no background GPU load.

## Problem

The solid render mesh was also the collision mesh. Every chunk cook was proportional to all
1x1 render faces (UVs, tangents, AO vertex colours, torches) and dominated the load:
VOX-04a measured **8.5 s** to mesh the 197-chunk ring, and streaming generated GT p95 15.69 ms.
Phase B already proved that async cooking that mesh is not safe (Chaos array-OOB crash).

## Change

1. **`FVoxelCollisionMesher`** (pure, worker-safe): reads a `FVoxelChunkSnapshot`, emits only
   solid faces exposed to a non-solid neighbour, and merges coplanar faces into maximal
   rectangles with a 2D greedy pass. Output has positions, indices and axis-aligned normals;
   no UV/tangent/vertex-colour data.
2. **`AChunkActor::CollisionMesh`**: invisible `UProceduralMeshComponent` with
   `QueryAndPhysics`, `ECC_WorldStatic`, complex-as-simple collision. `ProceduralMesh` (render)
   now has collision disabled; `NonSolidMesh` keeps its query-only torch collision.
3. **Worker output** carries `Collision` next to `Solid`/`NonSolid`; `ApplyMeshData` applies the
   render sections without collision and the collision section with collision. An identical
   collision index buffer uses `UpdateMeshSection`; otherwise `CreateMeshSection` replaces the
   section and cooks the new trimesh in one step. Cooking stays synchronous (no async cook).
4. **Streaming safety** found during validation:
   - persistent entity records activate only when their chunk has a cooked collision section;
   - `AWorldGenerator::GuardPlayerCollision` freezes the pawn while the chunk under it has no
     collision and clamps it to the last safe location if it already sank;
   - `-VoxelBenchNoMobs` also stops entity-record activation.
5. **Bench fix**: `FParse::Value` stops at commas, so `-VoxelBenchPose` had never applied; the
   pose is now parsed with `bShouldStopOnSeparator=false` and applied before the warmup, then
   the bench waits for the ring around the pose. `-VoxelBenchWalk` / `-VoxelBenchJump` exercise
   real character physics, and the fly pass keeps the authored Z.

## Measured

### Load (saved world, 197 chunks)

| Build | `BeginWorldLoad` → world ready |
|---|---:|
| VOX-04a (render-mesh collision) | 8.5 s |
| VOX-04b (greedy collision mesh) | **2.6 s** |

The ring data is complete at ~2.1 s and all 197 chunks are meshed at ~2.4 s.

### Fixed pose `(200,200,7898)` — 400 frames

- p50 **7.94 ms**, p95 8.75, p99 9.11; GT p50 3.50; GPU p50 7.13.
- 0 frames >16.7 ms.

### Fly route, 600 frames (X 222 → 15 485, 9 chunks)

- p50 10.16, p95 12.41, p99 15.69, max 24.30; 2 frames >16.7 ms (0.3 %).
- GT p50 2.89, p95 9.21; GPU p50 9.46.
- Z constant at 7 898; 0 falls, 0 stuck, 0 missing data/mesh.

### Walk route, 1800 frames (X 200 → 4 686, real physics + jump)

- p50 10.27, p95 11.44, p99 12.03, max 16.29; **0 frames >16.7 ms**.
- GT p50 2.79, p95 3.24; GPU p50 9.61.
- Z 7 798–8 188, end 8 088; 0 falls, 0 stuck, 0 missing data/mesh.

> Absolute frame times depend on the sampled area (forest/water at the pose is heavier than
> the old saved location). The comparable signal is the Game Thread: streaming spikes from the
> collision cook (GT p95 15.69 in VOX-04a) are gone; GT p95 is now 3–9 ms.

## Tests

- `Lamplighter.Voxel.CollisionMesherFlatSlab`: a 16×16×4 slab is 6 quads / 24 vertices / 36
  indices.
- `Lamplighter.Voxel.CollisionMesherCoversExposedFaces`: merged triangle area equals the
  brute-force exposed face area on a stepped terrain with cave pockets; no degenerate triangle.
- `Lamplighter.Voxel.CollisionMeshTrace`: placing Stone at (8,8,10) makes a `ECC_WorldStatic`
  trace hit at Z=1100; removing it clears the collider after `UpdateMesh`.
- Suite **89/89**.

## Guardrails

- Do not enable async cooking on any `UProceduralMeshComponent` section; the crash class is
  unresolved. The dedicated mesh is cheap enough for a synchronous cook.
- Collision merges faces regardless of block type (glass/stone/water are all solid); render
  materials and AO are unaffected.
- Non-solid blocks (torches) keep query-only collision and walk-through behavior.

## Files

- `Source/Lamplighter/Public/World/VoxelCollisionMesher.h`
- `Source/Lamplighter/Private/World/VoxelCollisionMesher.cpp`
- `Source/Lamplighter/Public/ChunkActor.h`, `Private/ChunkActor.cpp`
- `Source/Lamplighter/Private/WorldGenerator.cpp` (`FVoxelMeshResult`, `IsChunkCollisionReady`,
  `GuardPlayerCollision`)
- `Source/Lamplighter/Private/World/EntityRecordSubsystem.cpp`
- `Source/Lamplighter/Public/VoxelBenchSubsystem.h`, `Private/VoxelBenchSubsystem.cpp`
- `Source/Lamplighter/Private/Tests/VoxelCollisionMesherTests.cpp`,
  `ChunkCollisionTests.cpp`
- CSVs: `VoxelBench-1440_performance-20261212-204713.csv`,
  `VoxelBench-1440_stream-20261212-205616.csv`,
  `VoxelBench-1440_walk-20261212-205525.csv`
