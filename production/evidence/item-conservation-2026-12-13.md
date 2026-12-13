# Item-count conservation test (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **103/103** (`Lamplighter.Items.Conservation` added).

## What it covers

`FItemConservationTest` seeds the nine quick slots directly, then exercises the production
removal/split/merge paths and checks the total item count after every step:

- initial totals (Iron Ingot 15, Stone 3);
- `RemoveItemFromPlayerInventoryById` (4 removed, remainder 11);
- `RemoveItemFromPlayerInventorySlot` (3 removed from one slot, remainder 8);
- `GetStackSplitCount` + slot split (6 → 3 + 3, total stays 8);
- merge of two stacks into one slot (3 + 2 → 5, total stays 8);
- over-removal clamps to the available count and never produces negative stacks;
- clearing leaves zero.

The test asserts both the per-request result and the global total, so a duplicate/lost item in
any slot write fails the suite.

## Why

The M2 exit gate requires "Item-count conservation property tests pass". This is the first
explicit conservation test; it complements the existing removal, split and save round-trip tests.

## Limits

- It covers the quick-slot layer, not container/furnace transfers; those have their own
  round-trip and per-voxel tests.
- The add path (`TryAddItemToPlayerInventoryById`) needs a player actor/HUD; the test seeds slots
  directly instead.

## Container + furnace conservation (2026-12-13, suite 109/109)

- **`Lamplighter.POI.ContainerStackConservation`**: `TakeContainerStackAtVoxel` now moves the
  stack through the pure `LamplighterPOI::TakeContainerStack`. The test seeds three stacks
  (1 / 64 / 2), takes the middle, first and last, and checks the taken sum equals the initial
  total; an out-of-range index, an empty container, a zero block id and a zero count are all
  rejected without mutating the state.
- **`Lamplighter.Crafting.FurnaceConservation`**: loads 7 iron ore and 3 coal, ticks 8 s seven
  times and asserts after every cook that `ItemInputCount + ItemOutputCount == 7`, the fuel
  count never rises and the output never exceeds the ore. A further tick with empty input creates
  no ingot and burns no fuel; taking the output returns exactly 7 iron ingots.
- **Limits**: the container test covers the pure state move, not the world delivery/overflow path
  (a full inventory still spawns pickups and is exercised manually). The furnace test uses the
  legacy default state, not a placed per-voxel furnace.
