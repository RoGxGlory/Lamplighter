# ADR-0031: LIGHT-01 uses block-native generator and lamp with a local power field

## Status
Accepted

## Date
2026-12-12

## References
- `Source/Lamplighter/Public/Power/PowerRules.h`
- `Source/Lamplighter/Private/Power/PowerRules.cpp`
- `Source/Lamplighter/Public/WorldGenerator.h`
- `Source/Lamplighter/Private/WorldGenerator.cpp`
- `Source/Lamplighter/Private/ChunkActor.cpp`
- `Source/Lamplighter/Private/World/VoxelLightQuery.cpp`
- `design/gdd/lighting-power.md`
- `design/gdd/light-and-power.md`
- `production/evidence/light-01-powered-lamp-2026-12-12.md`

## Context

The canonical lighting GDD keeps torches infinite: they are the early-game border and must not
become a fuel chore. The phase-3 power GDD defines generators, batteries, cables, circuits and
shedding, but none of it exists yet. LIGHT-01 needs a first resource sink and a first powered
light so the player can experience "the generator is running, the lights are on" before the full
grid is built.

The voxel world already owns block placement, chunk save/load, the 16-light render pool and the
shared `VoxelLightQuery`. Adding a parallel actor-based device system would duplicate placement
and persistence. Adding a full cable/circuit graph now would be LIGHT-02-sized and delay the
first playable light.

## Decision

1. **Devices are voxel blocks.** `Generator` is block 28 and `Electric_Lamp` is block 29. They
   use the existing placement, chunk save/load and mesh paths. Fallback textures and quick-slot
   names are set until authored Block_DataTable rows exist.
2. **One active generator in v1.** The last placed Generator is active. Its state lives on
   `AWorldGenerator` (`bGeneratorActive`, `GeneratorVoxel`, `GeneratorBurnRemaining`).
3. **Coal is the fuel sink.** A Coal Ore block in the generator's 3×3×3 neighbourhood is silently
   consumed when the burn budget expires; one block burns for `GeneratorBurnSeconds` (80 s
   default). No item/UI fuel slot is required, and the consumed block persists in the chunk save.
4. **Power is a local field, not a circuit.** A lamp is powered when within `PowerFieldRadius`
   (8) Chebyshev blocks of the active generator. Cables, batteries, multiple circuits and
   shedding are explicitly deferred to LIGHT-02/phase 3.
5. **Lamp light is a gameplay quantity first.** `GetPowerLightAt` returns
   `max(0, 15 - distance)` within 8 blocks; `VoxelLightQuery::CalculateLightLevel` takes the max
   of sky, torch and powered-lamp contributions. Mob spawning and the Angel darkness gate use the
   same query, so an unpowered lamp changes nothing and a powered one opens the room.
6. **Rendering follows the same rule.** `AChunkActor` acquires a pool light for powered lamps,
   brighter/wider than a torch. The light is lifted above the solid lamp block so the block does
   not occlude its own pool.
7. **The v1 kit is a playtest aid.** `GivePowerKit` + `mdw.Power.GiveKit` seed the quick slots
   until ITEM-01 provides a crafting source. This is deliberately not a shipping acquisition
   path.

## Alternatives Considered

- **Make torches burn out.** Rejected: it contradicts the canonical lighting GDD's "torches are
  infinite" decision and turns the early game into a fuel chore before power exists.
- **Implement the full cable/battery/circuit graph now.** Rejected: LIGHT-02/phase-3 scope;
  LIGHT-01 is the first safe room, not the fortress economy.
- **Actor-based generator/lamp devices.** Rejected: duplicates placement, collision and
  persistence that the voxel block path already owns.
- **EU/s and battery storage in v1.** Rejected: no consumer variety yet; a burn timer on one
  generator is the smallest readable fuel loop.
- **A lamp that contributes light regardless of power.** Rejected: the whole point is that a
  blackout re-opens the darkness; light must follow the fuel.

## Consequences

### Positive

- A complete first loop exists: place generator → place lamp → place coal → light; fuel runs out
  → darkness returns.
- Blocks persist through the existing chunk save; no new save section.
- The gameplay light query and the render pool agree on which lamps are powered.
- Cables/batteries can be added later without changing the lamp block or the light query.

### Negative / limits

- One generator, a cubic field and no circuits: less interesting than the GDD's grid.
- The burn timer is transient; a reload restarts from the remaining coal blocks.
- The kit is console/Blueprint only until ITEM-01/crafting.
- Block 28/29 use fallback textures and names; authored art/data rows are future work.
- A single generator at a time means placing a second one silently replaces the first as the
  power source.

## Performance Implications

The power tick runs once per second and, when state changes, refreshes light acquisition on
loaded chunks. `GetPowerLightAt` scans a 17³ cube only when the query is within 16 blocks of the
generator; it is called from spawn/Angel light queries, not per frame. The render pool remains
capped at 16 shadowless lights.

## Migration Plan

- LIGHT-02 replaces the local field with cable/circuit connectivity and adds battery/shedding;
  the lamp block and `GetPowerLightAt` contract stay.
- Authored Block_DataTable rows can replace the fallback textures/names without code changes.
- The burn timer can move into a saved `FPowerInstance` section when per-device persistence is
  needed; the consumed coal blocks already round-trip.

## Validation Criteria

- `Lamplighter.Power.Rules`: power-field distance, lamp falloff, generator burn/refuel/offline.
- PIE: placement succeeds, generator activates after coal, lamp powers with light 15 and falloff
  15→7 at 8 blocks, the 4 s burn consumes coal and returns the lamp to darkness, night capture
  shows the sodium pool.
- Full suite green at **74/74** (2026-12-12).

## Related Decisions

- ADR-0011/0013 own the future incremental light field; this query remains the shared
  approximation.
- `design/gdd/lighting-power.md` owns torch/lamp levels and the infinite-torch decision.
- `design/gdd/light-and-power.md` owns the phase-3 grid that LIGHT-02 will implement.
