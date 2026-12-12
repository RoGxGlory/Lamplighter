# CRAFT-02 — Item furnace state persists across save/load (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **101/101** (`Lamplighter.Save.WorldStateRoundTrip` extended).
Save schema: `World.dat` **v6**; v1–v5 still load (furnace empty).

## What changed

- `FSavedItemFurnace` carries input/fuel/output ids and counts plus `BurnRemaining` and
  `CookProgress`.
- `FWorldSaveData::ItemFurnace` is serialized after the battery table; the loader reads it only
  for v6+, so older saves start with an empty furnace. Sanitize clamps slot counts to 0..64,
  ids to non-negative values and timers to 0..600 s; empty stacks clear their id.
- `AWorldGenerator::SaveWorldState` copies the live `UCraftingSmeltingSystem` item furnace fields
  into the save; `LoadWorldState` restores them before the first tick.
- One global item furnace is persisted; per-voxel furnace records remain future work.

## Verification

1. `-VoxelBenchFurnaceTest` (1440p, focused): grants Iron Ore + Coal, services the furnace,
   opens the FOURNAGE panel, captures `furnace-panel.png`, then quits through `EndPlay` →
   `World.dat` v6.
2. Reload with `-VoxelBenchFurnaceShow` (no grants, no service) and capture
   `production/evidence/furnace-restored.png`:
   - **MINERAI Iron Ore ×7**
   - **CARBURANT Wood Planks ×2**
   - **SORTIE Iron Ingot ×1**
   - **FLAMME 7 s · FOURNAISE ACTIVE** with the cook bar partially filled

The reloaded panel reads the restored stacks and timers from the save, proving the furnace state
survives a process restart, not just an in-memory tick.

- `Lamplighter.Save.WorldStateRoundTrip` now writes/reads all eight furnace fields and asserts
  them; the existing corruption/summary tests still pass.
- Full suite **101/101**.

## Limits / migration

- v1–v5 saves load with an empty furnace (documented migration); no data is lost from those
  versions because they never stored furnace state.
- Multiple placed furnaces still share one item-mode state; per-voxel furnace records are the
  next step if the game needs several independent furnaces.
