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
