# ADR-0027: Region-grid POIs, deterministic chapel layout, and nest records

## Status
Accepted

## Date
2026-12-12

## References
- `Source/Lamplighter/Public/World/POITypes.h`
- `Source/Lamplighter/Public/World/POILayout.h`
- `Source/Lamplighter/Private/World/POILayout.cpp`
- `Source/Lamplighter/Public/World/POIWorldSubsystem.h`
- `Source/Lamplighter/Private/World/POIWorldSubsystem.cpp`
- `Source/Lamplighter/Private/WorldGenerator.cpp` (`StampPOIInChunk`)
- `Source/Lamplighter/Public/World/EntityRecordSubsystem.h` (record v2)
- `design/gdd/poi-placement.md`, `design/gdd/weeping-angels.md`,
  `design/levels/poi-01-abandoned-chapel.md`
- ADR-0022 (records), ADR-0026 (world save v2)

## Context

Minecraft-style terrain is infinite and stateless, but the places that matter must be authored.
The previous world generator placed one village house per qualifying chunk with no landmark, no
index, no nest, and no saved instance state. The M1 loop needs one readable POI with a functional
Angel nest that survives save/load.

The constraints are:

- placement must be deterministic from the seed and O(1) per chunk;
- a POI may span several chunks, so generation must be order-independent;
- player edits must always win over POI geometry;
- the POI record is small and must persist; the geometry must not;
- the nest must spawn a finite number of persistent Angels and stay cleared.

## Decision

1. **Region grid with jitter.** One candidate per 1024×1024 region, jittered by ±192 blocks
   from the region center. The chapel footprint is 32×32 (inside the 64×64 cap), so it never
   crosses a region boundary.
2. **Pure layout builder.** `LamplighterPOI::BuildLayout` takes the seed plus height/biome
   samplers and returns a value-only `FPOILayout` (blocks, anchors, containers). It has no
   UObject, no mutable shared state, and no world query. The same seed always produces the same
   pad and blocks.
3. **Biome weights + hard constraints.** Chapel probability follows the biome table (Plains 5%,
   Forest 10%, Horror Forest 30%); a chosen candidate still fails if the corner slope exceeds
   3 blocks, the crypt lacks depth, or the landmark exceeds the world height. A failure is
   `None`, never a re-roll.
4. **Stamping, not building.** `AWorldGenerator::StampPOIInChunk` flattens the pad, feathers
   the 3-block edge, clears above the pad, and writes only the layout blocks that intersect the
   chunk. It runs after terrain/flora/village and **before** `LoadChunkDelta`, so saved player
   edits overwrite POI blocks.
5. **Cheap rejection.** The chunk first checks the deterministic candidate and a 19-block reach
   before constructing the block list. Layout work is proportional to the POI footprint, not
   to every chunk in the 1024-block region.
6. **Runtime record + chunk index.** `UPOIWorldSubsystem` stores `FPOIInstance` keyed by
   region, indexed by every chunk the pad touches. `GetPOIAtLocation`, `GetInstanceCountInChunk`
   and `GetAllPOIs` are read-only queries.
7. **Nest is finite and derived.** A chapel starts with 2 anchors and
   `AngelNestRemaining = 2`. The subsystem spawns one Angel per anchor when the anchor chunks
   are entity-ticking, tags them with `NestId`/`POIRegion`, and counts live records by that id.
   A death removes the record; the next pass lowers `AngelNestRemaining`. At zero the nest is
   cleared and never respawns.
8. **Record v2 carries nest membership.** `FEntityRecord` gained `NestId` and `POIRegion`;
   `Entities.dat` is version 2 and still reads version 1 (empty membership). This is what lets
   a restored Angel keep its nest after chunk unload and save/load.
9. **World save v2 carries POIs.** `FWorldSaveData` gained a bounded POI array. Version 1 saves
   still load; version 2 adds region, type, pad origin, nest id/remaining/spawn/cleared flags,
   anchors, discovery and looted-container ids.
10. **Debug/authoring switch.** `bForceChapelPOI` bypasses the biome roll but not the terrain
    constraints; it is for PIE/content review only and is not a gameplay default.

## Alternatives Considered

- **Per-chunk random structures.** Rejected: no landmark, no cross-chunk consistency, no place
  to store nest state.
- **Runtime search for a flat site.** Rejected: unbounded neighbourhood query and order-dependent
  results.
- **A UObject layout cache built on the generation worker.** Rejected for v1: the current
  generation pass is synchronous on the Game Thread, and a UObject cache would become unsafe as
  soon as meshing moves to workers. A value-only builder is ready for that move.
- **Spawning the nest in `BeginPlay` regardless of chunks.** Rejected: it would create actors in
  non-simulated chunks. The nest waits for `EntityTicking`.

## Consequences

### Positive

- One deterministic, readable POI with a real crypt, spire, containers and two Angel anchors.
- POIs never overwrite a player edit; the save format remains backward compatible.
- Nest state survives chunk unload, quit and reload, and is fully testable.
- The subsystem has no per-frame work: a 1 s timer over a small instance map.

### Negative / limits

- Only the chapel is implemented. The enum reserves the other POI families.
- Container contents are authored defaults; looting is not yet wired to an item/inventory system
  (`ITEM-02`). `LootedContainers` is stored but not mutated by gameplay yet.
- Feathering is a 3-block Chebyshev blend, not a full slope mask; cliff-adjacent candidates are
  rejected by the corner constraint instead.
- The region grid is evaluated for every generated chunk near a candidate, but the full layout
  is only built within the reach band.

## Validation

- `Lamplighter.POI.LayoutDeterministic`: stable pad, block count, anchors and containers.
- `Lamplighter.POI.RejectsSteepTerrain`: 12-block slope and insufficient height rejected.
- `Lamplighter.POI.ChunkIndex`: pad chunks indexed, unrelated chunk empty, location queries.
- `Lamplighter.Save.WorldStateRoundTrip`: POI record fields, anchors and looted ids round-trip.
- `Lamplighter.Entities.RecordPersistence`: `NestId`/`POIRegion` round-trip in `Entities.dat` v2.
- PIE: chapel floor Stone, wall Cobblestone, spire Torch, crypt air; two Angels spawned with
  `NestId = POI_0_0`; killing one lowered the nest to 1; save/reload restored the remaining
  Angel and player at the chapel.
- Full suite: **65/65 Success** on 2026-12-12.
