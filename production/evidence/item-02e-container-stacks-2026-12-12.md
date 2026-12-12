# ITEM-02e — Per-stack container take and remaining persistence (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **98/98**.
UI evidence: `production/evidence/container-panel.png` (updated with per-row PRENDRE).

## What changed

- **Container state**: `FPOIInstance` gains `TArray<FPOIContainerState> ContainerStates`
  (id + remaining `FPOIItemStack` list). The state is created from the authored
  `FPOIContainerSpec.DefaultContents` the first time a container is opened.
- **API**:
  - `GetContainerContentsAtVoxel` returns the current remaining stacks (initialising the state);
  - `TakeContainerStackAtVoxel(Voxel, Player, StackIndex, …)` delivers exactly one remaining stack
    to the quick slots (overflow spawns pickups), removes it from the state, and marks the
    container looted when empty;
  - `TryLootContainerAtVoxel` takes all remaining stacks through the same state;
  - `AWorldGenerator::TakePOIContainerStackAtVoxel` broadcasts `OnPOIContainerLooted` for the
    taken amount.
- **Save v5**: POI records now serialize container states after the looted ids
  (`id`, stack count, `(uint8 BlockID, int32 Count)*`). v1–v4 saves still load with empty states;
  the authored defaults are created on first open. Sanitize caps 64 states/POI, 32 stacks/container
  and clamps counts.
- **UI**: each container row has a `PRENDRE` button (bound through a per-row dynamic proxy) that
  takes that stack and refreshes/removes the row; `TOUT PRENDRE` still takes everything. The panel
  closes when the last stack is taken.

## Screenshot

`container-panel.png` (standalone, fixed pose, focused):

- CHAPELLE ABANDONNÉE / RELIQUAIRE / CONTENEUR
- Diamond Ore ×1 [PRENDRE], Diamond Block ×2 [PRENDRE], Torch ×6 [PRENDRE]
- BUTIN UNIQUE — LE CONTENEUR RESTERA VIDE
- TOUT PRENDRE / FERMER

## Validation

- `Lamplighter.Save.WorldStateRoundTrip` includes a partial `CandleCache` state (Torch ×6) and
  asserts the id/stack/count round-trip through save v5.
- The existing `ContainerLookup` and loot tests still pass; full suite **98/98**.
- The take path uses the same quick-slot/overflow delivery as the previous take-all loot.

## Remaining (ITEM-02f)

- A view model / drag-drop inventory and taking individual units (split stacks).
- Containers beyond the chapel (chests/crates) and authored container art.
- The legacy HUD restyle and localization of the new panel labels.
