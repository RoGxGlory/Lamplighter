# ADR-0026: Versioned World Save v2 (player, time, weather, inventory)

## Status
Accepted

## Date
2026-12-12

## References
- `Source/Lamplighter/Public/World/WorldSaveSystem.h`
- `Source/Lamplighter/Private/World/WorldSaveSystem.cpp`
- `Source/Lamplighter/Private/WorldGenerator.cpp` (`LoadWorldState`, `SaveWorldState`, `ApplyLoadedPlayerState`)
- `Source/Lamplighter/Private/PlayerVitalSystem.cpp` (`RestoreSaveState`)
- `Source/Lamplighter/Private/UI/MainMenuWidget.cpp` (Continue)
- ADR-0022 (entity records), ADR-0023 (GAS stats), ADR-0025 (persistence)
- `Docs/architecture/minecraft-gap-register.md` §12

## Context

Before this decision, the game persisted only modified chunk deltas and `Entities.dat`.
A new session rebuilt the world from the seed, but:

- the player always spawned at the terrain surface, losing their base position;
- health, stamina, armor, XP, level, and tool tier reset;
- quick slots were process-static and could leak from one world into another;
- time of day, day count, and weather restarted;
- the title screen's Continue button opened the first directory alphabetically, not the most
  recent world, and had no name to show.

Chunks and entity records already had magic/version headers. The missing state needed the same
durability guarantees: a versioned header, bounded decoding, atomic replacement, and a safe
fallback when the file is unreadable.

## Decision

1. **One plain-data `FWorldSaveData` per world.** It carries the world name and seed, player
   transform, vitals snapshot, tool tier, time/day/weather state, and up to 9 quick slots.
   The type has no UObject references, so it is unit-testable and can later move to a worker.
2. **`World.dat` lives in the world directory** next to `Entities.dat` and `Chunk_*.dat`.
   The world directory remains `Saved/SaveGames/World_<seed>`.
3. **Version 1 format** is explicitly encoded (`WorldSaveVersion = 1`):
   `uint32 'LAMP' | int32 version | bounded UTF-8 name | seed | player flag | transform |
   vitals | tool tier | time/weather | slot count | slots`.
   The world name is length-prefixed and bounded to 256 bytes; the slot count is bounded to 64
   before allocation; all floats/ints are clamped on load.
4. **Writes are atomic.** The encode goes to `World.dat.tmp`, then `IFileManager::Move`
   replaces `World.dat`. A crash leaves the previous complete file, never a half-written one.
5. **Corrupt files are rejected as a whole.** A bad magic/version, truncated table, or
   out-of-range value returns false and leaves the output struct untouched. The game logs the
   reason and falls back to a fresh world; it never applies a partial save.
6. **Player restore is deferred to the first tick with a valid pawn.** `WorldGenerator` consumes
   the saved location for chunk streaming immediately, but applies the transform and vitals
   after `PlayerVitalSystem` has initialized GAS. Health is clamped to `[1, MaxHealth]` so a
   save written at the moment of death cannot trap the player in a death loop.
7. **Quick slots are world-owned state.** They are read/written through
   `UQuickSlotsInventorySystem::GetAllQuickSlots`/`SetQuickSlotData`; a new world without
   `World.dat` clears them instead of inheriting the previous world's static array.
8. **Continue resumes the most recent valid world.** `FindLatestWorldDirectory` prefers the
   timestamp of `World.dat`, then the directory timestamp, and ignores empty folders.
   `ReadWorldSummary` supplies the authored name and seed; legacy folders fall back to the
   seed encoded in the folder name.
9. **Chunks and records keep their own files.** `SaveWorld` writes `World.dat` first, then
   modified chunk deltas, then `Entities.dat`. The three formats remain independently
   versioned.

## Alternatives Considered

- **A single `USaveGame` object.** Rejected: it pulls in the SaveGame serialization path,
  makes the format harder to bound-check, and does not give atomic replacement for free.
- **Appending player state to `Entities.dat`.** Rejected: entities and world state have
  different lifetimes and versions; merging them would force a version bump for unrelated
  changes.
- **Saving every chunk on every save.** Rejected: only modified chunks have deltas; unchanged
  chunks are regenerated from the seed. Full chunk snapshots remain `SAVE-02` if needed.
- **Applying the saved transform in `BeginPlay` immediately.** Rejected: the pawn and its GAS
  component may not exist yet, and a restore before `InitializeGAS` is overwritten by the
  component's defaults.

## Consequences

### Positive

- A world can be left and resumed with the same player position, stats, inventory, time,
  weather, chunks, and mob records.
- Continue is deterministic and shows/uses the authored world name.
- The encoder is testable without a world; three automation tests cover round-trip,
  corruption fallback, and latest-world selection.
- The format is ready for `SAVE-02` (async encode + atomic replacement) and `SAVE-03`
  (schema migrations).

### Negative / limits

- POI instance state is not included yet: the POI system (`POI-02`) does not exist. When it
  lands, `FWorldSaveData` gains a POI section and the version increments.
- Active gameplay effects (burning/poison) and per-furnace state are not saved. They are
  `COMBAT-04`/`CRAFT-02`; the world save is the transport, not the owner.
- The save is synchronous. `SAVE-02` moves encode/write to a worker and keeps the atomic
  replace.
- `World.dat` grows with the quick-slot table and future POI/inventory sections; the current
  file is ~200 bytes.

## Validation

- `Lamplighter.Save.WorldStateRoundTrip`: all fields and 9 slots round-trip.
- `Lamplighter.Save.CorruptFileFallsBack`: a 5-byte garbage file is rejected; a valid save
  then replaces it.
- `Lamplighter.Save.LatestWorldSelection`: the newest `World.dat` timestamp wins.
- Full suite: **62/62 Success** on 2026-12-12.
- PIE: a saved session resumed location, rotation, health, XP/level, time and quick slot 3;
  `EndPlay` now preserves the last player snapshot when the pawn is already gone. Evidence:
  `production/evidence/save-01-pie-2026-12-12.md`.
