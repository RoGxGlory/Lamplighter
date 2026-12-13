# ADR-0044: Per-voxel furnace states and World.dat v7

## Status
Accepted

## Date
2026-12-13

## References
- `Source/Lamplighter/Public/CraftingSmeltingSystem.h`
- `Source/Lamplighter/Private/CraftingSmeltingSystem.cpp`
- `Source/Lamplighter/Public/World/WorldSaveSystem.h`
- `Source/Lamplighter/Private/World/WorldSaveSystem.cpp`
- `Source/Lamplighter/Private/WorldGenerator.cpp`
- `Source/Lamplighter/Public/UI/FurnaceWidget.h`
- `Source/Lamplighter/Private/UI/FurnaceWidget.cpp`
- `production/evidence/craft-02b-per-voxel-furnaces-2026-12-13.md`

## Context

CRAFT-02 persisted a single global item furnace. Every placed Furnace shared its slots and
timers, so two furnaces could not cook different items and breaking one left a ghost state. The
game now supports multiple furnace blocks through the building loop; the furnace must be a place
in the world, not a singleton.

The existing `UCraftingSmeltingSystem` exposes individual `ItemInputID/...` fields and no-state
methods used by tests and the one-shot `SmeltItemById` API. Replacing them wholesale would break
Blueprint callers and automation.

## Decision

1. **A value state per furnace.** `FItemFurnaceState` holds the six stack fields and two timers.
   `TMap<FIntVector, FItemFurnaceState>` on the crafting system keys it by world voxel.
2. **Keep the legacy fields as a default state.** The no-state methods adapt the global fields
   into a temporary `FItemFurnaceState`, call the state-based implementation and write back. Tests
   and one-shot Blueprint calls keep working; placed furnaces use the map.
3. **Tick every placed state once per world frame.** `TickItemFurnaces` iterates the map; the
   output gate, fuel billing and partial cook carry-over are the same code as before.
4. **Interaction passes the voxel.** `ServiceFurnaceFromInventoryAtVoxel` and
   `UFurnaceWidget::ShowFurnace(Generator, Voxel)` read/write the state at the clicked block.
5. **Breaking drops the contents.** The block-break path reads the state, spawns item pickups for
   input/fuel/output and removes the entry.
6. **World.dat v7.** The v6 global record stays for compatibility; v7 appends a count-prefixed
   array of `(voxel, 8 state fields)`. v1–v6 load; a v6 global furnace is queued as a pending
   legacy state and applied to the first furnace created/opened after migration.

## Alternatives Considered

- **Remove the global fields entirely.** Rejected: it breaks Blueprint-exposed properties, tests
  and the one-shot `SmeltItemById` path for no gameplay gain.
- **Actor-based furnace components.** Rejected: the voxel block owns placement/persistence; a
  component actor would duplicate block saving and break when chunks unload.
- **Save only the global record (v6).** Rejected: multiple furnaces would lose their contents on
  reload, the exact bug this ADR fixes.
- **Drop the v6 global state on migration.** Rejected: it can hold real ore/fuel/output; applying
  it to the first furnace preserves the player's materials.

## Consequences

### Positive

- Independent furnaces: different ores/fuels/timers per block.
- The panel and save are per placed furnace.
- Legacy APIs/tests remain source-compatible.
- Breaking a furnace no longer leaves a cooking ghost.

### Negative / limits

- Every placed furnace ticks and is saved; there is no sleep/culling yet.
- Break drops are separate pickups, not one authored loot bundle.
- A v6 global state has no voxel, so it is applied to the first furnace opened post-migration.

## Migration Plan

- v1–v6: `Furnaces` is empty; the v6 global record becomes the pending migration state.
- v7: read/write the per-voxel array; keep the global record for legacy calls.
- Future: a furnace UI list or per-chunk state streaming can replace the flat map without changing
  the save layout.

## Validation Criteria

- `Lamplighter.Crafting.PerVoxelFurnaces` proves independent cooking, removal and one-time legacy
  migration.
- `Lamplighter.Save.WorldStateRoundTrip` covers the v7 record.
- Standalone service → quit → reload shows the same ore/fuel/output/flame
  (`furnace-per-voxel-restored.png`).
- Full suite green at **102/102** (2026-12-13).
