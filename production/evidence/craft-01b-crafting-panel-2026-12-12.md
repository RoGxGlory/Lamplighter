# CRAFT-01b — Native 3×3 crafting table panel (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **101/101** (`Lamplighter.Items.QuickSlotRemoval` added).
UI evidence: `production/evidence/crafting-panel.png`, `crafting-result.png`.

## What changed

- `UCraftingWidget` (native UMG): **ÉTABLI** panel with a 3×3 grid, live **SORTIE** preview,
  **FABRIQUER / VIDER / FERMER**, and the nine quick slots as the source row.
  - Click a quick slot: move one item into the first empty grid cell.
  - Click a grid cell: return that stack to the inventory (overflow becomes a pickup).
  - The output preview and FABRIQUER state come from `FCraftingRecipeRegistry::TryMatch` on every
    change; the panel never owns inventory or recipe data.
  - **FABRIQUER** consumes one unit from each matched cell, grants the output and refreshes.
  - Closing returns every grid stack first, so materials cannot be lost.
  - `PlaceItemInGrid` and `CraftCurrentRecipe` are public for the bench and future drag-drop.
- `UQuickSlotsInventorySystem::RemoveItemFromPlayerInventoryById` consumes exact counts across
  slots, normalizes emptied slots and refreshes the legacy HUD.
- Crafting Table interaction opens the native panel (the legacy `OnCraftingTableOpened` broadcast
  is still emitted for Blueprint compatibility).
- `AGameplayPlayerController` creates the panel at Z 46; `GetCraftingWidget`.
- Bench `-VoxelBenchCraftTest`: grants 8 planks, opens the panel, places a 2×2 plank block,
  captures the preview at frame 200 and calls `CraftCurrentRecipe` at 220 for the result capture.

## Screenshots

`crafting-panel.png` (standalone, focused, 2560×1440):

- ÉTABLI / GRIS 3×3 — RECETTES; 2×2 Wood Planks in the grid (square icons);
- SORTIE: **Crafting Table ×1** with the table icon; FABRIQUER enabled;
- INVENTAIRE: Wood Planks stack left in slot 1; HUD label **Wood Planks**.

`crafting-result.png` (same run, frame 240, after FABRIQUER):

- grid empty (planks consumed);
- inventory slot 1 keeps the 4 remaining planks, slot 2 holds the crafted Crafting Table;
- status **FABRIQUÉ : Crafting Table ×1**;
- the HUD quick bar shows the new table item.

## Validation

- `Lamplighter.Crafting.RegistryMatch/RegistryValidation`: recipe matching core.
- `Lamplighter.Items.QuickSlotRemoval`: exact removal across slots, partial stacks, unknown ids.
- Full suite **101/101**; standalone run captured both screenshots without errors.
- The panel rebuilds only when the inventory signature changes, so the 0.5 s tick cannot swallow
  a click by destroying the hovered button.

## Limits

- Click-to-place moves one unit at a time; drag/drop and shift-click split stacks are future UI
  polish. Recipe book/hand 2×2 grid are not exposed yet.
- The legacy `WB_QuickSlots` count text is still absent (UI-01 restyle).
