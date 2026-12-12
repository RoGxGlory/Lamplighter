# ADR-0038 — Dedicated greedy collision mesh for voxel chunks

- **Status:** Accepted (2026-12-12)
- **Deciders:** user, technical director
- **Related:** ADR-0011, ADR-0022, VOX-03b, VOX-04a, VOX-04b
- **Evidence:** `production/evidence/vox-04b-collision-mesh-2026-12-12.md`

## Context

The solid render mesh doubled as the collision mesh. Chaos cooked every 1x1 render face, including
UV/tangent/AO data and torches, on the Game Thread. VOX-04a showed the cost: 8.5 s to mesh the
197-chunk ring and GT p95 15.69 ms while streaming. Phase B proved that moving that cook to a
worker on `UProceduralMeshComponent` crashes Chaos when the section is replaced.

## Decision

1. Build a **collision-only mesh** from `FVoxelChunkSnapshot`: solid faces exposed to a non-solid
   neighbour, merged into maximal coplanar rectangles by a 2D greedy pass
   (`FVoxelCollisionMesher`). It carries positions, indices and axis normals only.
2. Apply it to a dedicated invisible `UProceduralMeshComponent` (`CollisionMesh`) with
   `QueryAndPhysics` and complex-as-simple collision. Disable collision on the render
   `ProceduralMesh`; keep the non-solid torch mesh `QueryOnly`.
3. Generate the collision data on the same snapshot mesh worker and publish it with the render
   mesh. Cooking remains **synchronous**; identical index buffers take the update path, changed
   topology uses `CreateMeshSection` (one-step replacement, no empty-collider window).
4. Gate persistent entity activation and player movement on a cooked collision section:
   records wait for `IsChunkCollisionReady`, and `GuardPlayerCollision` freezes the pawn if it
   outruns the ring and clamps a sinking pawn to its last safe location.
5. Keep the render mesh visual data unchanged; merging ignores block type because every solid
   block blocks the same way.

## Alternatives

- **Async cook on the render mesh**: rejected; reproducible Chaos crash (Phase B).
- **Heightfield-only collision**: rejected; caves and overhangs would lose their floors/ceilings.
- **Per-block simple boxes**: rejected; thousands of bodies per chunk and worse trace cost.
- **Keep the render-mesh collision**: rejected; 8.5 s load and GT p95 15.69 ms streaming.
- **Greedy collision with material splits**: rejected; collision does not need materials, and
  splitting would multiply quads.

## Consequences

- Positive: load 8.5 → **2.6 s**; streaming GT p95 15.69 → 4.1 ms on the VOX-04a route; walk and
  fly routes show 0 frames >16.7 ms / 0.3 % and no fall-through; collision cook is now a few large
  quads.
- Negative: collision vertices duplicate a subset of render positions; a second PMC per chunk;
  greedy quads create T-junctions along height steps (harmless for capsule traces in practice).
- Risks: a chunk without a solid block would have no collision section; every generated chunk has
  bedrock at Z=0, so this does not occur. The pawn guard can briefly freeze movement when the ring
  is outrun; it resumes automatically.

## Validation

- `Lamplighter.Voxel.CollisionMesherFlatSlab`, `.CollisionMesherCoversExposedFaces`: exact exposed
  area, 6 quads for a flat slab, no degenerate triangle.
- `Lamplighter.Voxel.CollisionMeshTrace`: place/remove a Stone block, world-static trace hits and
  clears correctly after `UpdateMesh`.
- Standalone fixed pose, 9-chunk fly and 2.8-chunk walk with real physics: no missing chunks, no
  falls, no stuck mobs. 89/89 automation.
- Do not retry async cooking on `UProceduralMeshComponent` without a dedicated collision
  representation change and a new ADR.
