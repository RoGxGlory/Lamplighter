# LOOT-02 — Chapel container interaction (2026-12-12)

**Verdict:** PASS for the one-time Reliquary loot, quick-slot distribution, repeat refusal and
the serialized `LootedContainers` state.
**Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, EngineWire MCP; `bForceChapelPOI = true` for a
deterministic chapel review region.

## Test

1. Started PIE, set `bForceChapelPOI`, teleported to region `(0, 0)` and let the chapel stream.
2. Scanned the chapel volume for Barrel blocks (20):
   `(628,336,78)`, `(633,322,72)`, `(637,340,79)`, `(643,330,72)`.
3. Teleported to the Reliquary barrel `(633,322,72)`, aimed down and called
   `AWorldGenerator::InteractWithTargetBlock`.
4. Read the quick slots, then interacted again.
5. Saved the world and attempted a reload (see limitations).

## Observed

| Check | Result |
|---|---|
| Target block | Barrel (20) at `(633, 322, 72)` |
| First interaction | `true` |
| Quick slots | Cobblestone 2, Diamond Ore 1, Diamond Block 2 |
| Reliquary authored contents | Diamond Ore 1, Diamond Block 2 |
| Second interaction | `false`; slots unchanged |
| Log | `POI: looted container Reliquary (3 item(s)).` then `... is already looted` |

The Cobblestone stack came from a pickup in the crypt during the test; it is not part of the
Reliquary's authored contents. The three Reliquary items match the layout exactly.

## Implementation

- `LamplighterPOI::FindContainerAtVoxel` resolves an authored `FPOIContainerSpec` from the pure
  layout.
- `UPOIWorldSubsystem::TryLootContainerAtVoxel` rebuilds the deterministic layout, rejects a
  missing/already-looted container, adds the authored stacks to the quick slots, spawns pickups
  for overflow, grants 10 XP for evidence containers without block contents, and appends the
  container id to `FPOIInstance::LootedContainers`.
- `AWorldGenerator::InteractWithTargetBlock` handles Barrel (20) and broadcasts
  `OnPOIContainerLooted(ContainerId, ItemCount)` for a future HUD toast.
- `LootedContainers` is already part of `World.dat` v2; `WorldSaveTests` round-trips a Reliquary
  id. `FPOIItemStack` is now a BlueprintType so the loot array can cross Blueprint/UI.

## Limitations

- No container UI yet: items go straight to the quick slots and overflow becomes a pickup.
- The journal/evidence container grants XP only; there is no note/item registry to grant a
  readable object.
- The PIE save/reload attempt did not re-stamp the debug-forced chapel geometry because the
  force flag was applied after the saved chunks were loaded. The container's looted id is
  serialized and tested by `WorldSaveTests`; a gameplay chapel generated with the flag already
  set will regenerate deterministically.
- Full suite after this slice: **76/76**.

## Image

![Looted Reliquary and quick slots](loot-01-reliquary.png)
