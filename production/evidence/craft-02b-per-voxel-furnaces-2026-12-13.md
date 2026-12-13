# CRAFT-02b — Per-voxel furnaces and save v7 (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **102/102** (`Lamplighter.Crafting.PerVoxelFurnaces` added).
Save schema: `World.dat` **v7**; v1–v6 still load.

## What changed

- `FItemFurnaceState` is the shared furnace state (input/fuel/output ids+counts, burn, cook).
- `UCraftingSmeltingSystem` now keeps `TMap<FIntVector, FItemFurnaceState> ItemFurnaces`:
  - `FindOrCreateItemFurnace(Voxel)` creates/returns the state;
  - `TickItemFurnaces(DeltaTime)` advances every placed furnace independently;
  - `RemoveItemFurnace`, `GetAllItemFurnaces`, `RestoreItemFurnaces`, `ClearItemFurnaces`;
  - v6 migration: an unbound legacy state is applied to the first furnace created, then
    cleared (`SetPendingLegacyFurnace`).
- The existing fields and no-state methods remain as the legacy/default state, so the one-shot
  `SmeltItemById` tests and Blueprint calls are unchanged.
- `AWorldGenerator::ServiceFurnaceFromInventoryAtVoxel` services the furnace at the interacted
  block; the interaction passes the actual voxel to the widget.
- `UFurnaceWidget` stores the opened voxel and reads/writes that state; the FOURNAGE panel now
  shows one placed furnace, not a global shared one.
- Breaking a Furnace drops its input/fuel/output as `ABlockItemPickup`s and removes the state, so
  no ghost furnace keeps cooking.
- Save v7 writes `TArray<FSavedItemFurnaceRecord>` after the v6 global record. Sanitize caps 4096
  records, clamps voxels and the eight state fields. v1–v6 load; a v6 global furnace becomes the
  pending migration state.

## Verification

- `Lamplighter.Crafting.PerVoxelFurnaces`: two furnaces cook iron and gold independently, removing
  one leaves the other, and the pending v6 state applies exactly once.
- `Lamplighter.Save.WorldStateRoundTrip`: a v7 record round-trips voxel + all eight fields.
- Standalone: furnace test at voxel (0,0,0) → save; reload without servicing shows
  **Iron Ore ×7, Coal ×7, Iron Ingot ×1, FLAMME 69 s**
  (`furnace-per-voxel-restored.png`). `furnace-per-voxel-panel.png` is the serviced panel before
  the save.
- Full suite **102/102**.

## Limits

- Multiple furnaces now work, but there is no per-furnace UI list or distance culling; every
  placed state ticks and is saved.
- A furnace's contents drop as separate pickups on break; no authored loot table yet.
- v6 global state is applied to the first furnace opened after migration, not to a known voxel.
