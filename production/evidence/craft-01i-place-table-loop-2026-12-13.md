# CRAFT-01i — Crafted table → place → interact loop (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **103/103**.
Evidence: `place-table-before.png`, `place-table-after.png`, `place-table-panel.png`.

## What changed

- **Placement fix**: `ConsumePlacementItem` decremented the selected quick slot but never
  refreshed the legacy HUD, so a placed block's icon/count stayed on screen. It now calls
  `RefreshPlayerQuickSlotHud` after the write (selected-slot and headless fallback paths).
- **Bench hook**: `AGameplayPlayerController::DebugPlaceBlock` exposes the C++ placement pipeline
  to the benchmark without an input event.
- **Purge**: `AWorldGenerator::PurgePlacedTables` removes crafting-table blocks around the local
  player (debug/bench cleanup), and `-VoxelBenchPurgeTables` calls it.
- `-VoxelBenchPlaceTable` gives one Crafting Table item, selects slot 1, places it through the
  C++ path at a downward-looking pose and then calls `InteractWithTargetBlock`.

## Verification

Standalone run (`-VoxelBenchPlaceTable -VoxelBenchPose=200,200,7898,0,-30`):

- log `PlaceTable: found 1 crafting table block(s) near the pawn` (a first pitch of -60 produced
  `BlockedByPawn`, showing the placement validation still works);
- log `Interacted with Crafting Table at (4, 2, 78)`, `interact returned 1`;
- `place-table-before.png`: aiming down at the ground, empty inventory;
- `place-table-after.png` / `place-table-panel.png`: the ÉTABLI panel is open, the inventory row
  is empty and the HUD slot no longer holds the table — the item was consumed and the HUD
  refreshed.

Cleanup: `-VoxelBenchPurgeTables` removed **1** leftover table, a second run removed **0**.

## Why

This closes the crafted-table loop that the 15-minute route depends on: craft the table in the
2×2 grid, place the item (selected slot, correct consumption), and interact with the placed block
to open the 3×3 panel. It also caught the stale-HUD bug.

## Limits

- The bench places via the C++ pipeline; the default game still lets the Blueprint own placement
  unless `bCppOwnsPlacement` is enabled. The selected-slot fix is shared by both paths through
  `ConsumePlacementItem`.
- The purge scans a fixed 17×17×9 region around the player; it is a debug tool, not a shipping
  mechanic.
