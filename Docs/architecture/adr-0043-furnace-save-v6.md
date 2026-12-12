# ADR-0043: World save v6 persists the single item furnace

## Status
Accepted

## Date
2026-12-12

## References
- `Source/Lamplighter/Public/World/WorldSaveSystem.h`
- `Source/Lamplighter/Private/World/WorldSaveSystem.cpp`
- `Source/Lamplighter/Private/WorldGenerator.cpp`
- `Source/Lamplighter/Private/Tests/WorldSaveTests.cpp`
- `production/evidence/craft-02-furnace-save-2026-12-12.md`
- `Docs/architecture/adr-0026-world-save-v2.md`

## Context

`UCraftingSmeltingSystem` owns an item-mode furnace (`ItemInput/Fuel/Output`, burn and cook
timers) separate from the legacy block-id furnace. The state lived only in memory: quitting lost
the ore, fuel, partial burn and partially cooked item. CRAFT-02 requires furnace state to survive
save/load with a documented migration.

The game currently has one global item furnace shared by placed Furnace blocks; there is no
per-voxel furnace registry or per-furnace UI binding.

## Decision

1. **Add a fixed furnace record to `FWorldSaveData`** (`FSavedItemFurnace`): input/fuel/output
   ids and counts, `BurnRemaining`, `CookProgress`.
2. **Bump `World.dat` to v6.** The record is written after the battery table. v1–v5 loads leave
   the furnace empty, which is the correct migration because those versions never stored it.
3. **Sanitize on load and save**: counts 0..64, ids non-negative, timers 0..600 s; a zero count
   clears the id. A corrupted furnace section rejects the whole save like every other table.
4. **Copy through `AWorldGenerator`**: `SaveWorldState` reads the live component; `LoadWorldState`
   writes the fields back before the first furnace tick. The save format stays independent of
   UObjects and testable as plain data.
5. **Persist one global furnace** until per-voxel records exist. Document this limit rather than
   pretending each placed furnace is independent.

## Alternatives Considered

- **Per-voxel furnace map now.** Rejected for this slice: the UI and interaction currently open
  one shared state, so a map would add schema and lookup complexity without a behavior change.
  It remains the natural CRAFT-02b when multiple furnaces matter.
- **Save the furnace inside chunk deltas.** Rejected: furnace state is gameplay data, not voxel
  geometry; chunk files are rewritten independently and would make the furnace follow block
  edits incorrectly.
- **No version bump, append trailing bytes.** Rejected: the loader validates the whole file and
  v6 is the explicit migration signal. Keeping one version counter is simpler than optional
  trailing sections.

## Consequences

### Positive

- Ore, fuel, output, remaining burn and cook progress survive quit/continue.
- Older saves remain readable; no data is fabricated for them.
- The round-trip test covers all eight fields.

### Negative / limits

- Multiple placed furnaces share one state; a per-voxel record is future work.
- Save v6 is a new on-disk version; any external tool reading v5 needs the eight-field update.

## Migration Plan

- v1–v5: furnace starts empty; no other fields change.
- CRAFT-02b can replace the single record with a `TArray<FSavedItemFurnaceRecord>` (voxel + state)
  and keep the v6 global record as the fallback for the first furnace.

## Validation Criteria

- `Lamplighter.Save.WorldStateRoundTrip` writes and reads all furnace fields.
- Standalone: service the furnace, quit (saves v6), reload without servicing, and the FOURNAGE
  panel shows the same stacks and timers (`furnace-restored.png`).
- Full suite green at **101/101** (2026-12-12).
