# UI-01e — Click-to-select a quick slot + placement widget fix (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **101/101**.
Evidence: `inventory-select-before.png`, `inventory-select-after.png`.

## What changed

- `UQuickSlotsInventorySystem::SetSelectedQuickSlotIndex` now calls the **`SelectedSlotID` custom
  event** exposed by `WB_QuickSlots` (via `FindFunctionByName` + `ProcessEvent`, writing the index
  into any int/byte parameter). This is the same code path as pressing a number key, so the HUD
  updates its internal selection, highlight images and selected name. A property-write fallback
  keeps `SelectedID`/`SelectedSlotID` in sync if the event is ever renamed.
- Clicking an inventory slot with an empty hand now selects that quick slot; clicking a grid/table
  slot with a held stack still places items (held mode unchanged).
- **Placement bug fix**: `AGameplayPlayerController::HandlePlacePressed` was calling
  `GetSelectedQuickSlotIndex(InventoryWidget)`; the inventory widget has no `SelectedID`, so the
  result was always 0. It now resolves the actual `WB_QuickSlots` widget
  (`ResolveQuickSlotsWidget`) and places from the real selected slot.

## Verification (real mouse input)

The `-VoxelBenchInventoryDrag` sequence from UI-01d, plus a final left-click on slot 2
(cobblestone) after the held-stack placements:

`inventory-select-after.png`:

- slot 1 planks ×4, slot 2 cobblestone ×3 (**selected**, sodium ring), slot 3 planks ×2,
  slots 4/5 planks ×1;
- `SELECTED Cobblestone`, HUD selected label **Cobblestone**;
- the HUD quick bar selection follows the click, not just the inventory panel.

This also proves the placement path now reads the selected slot rather than slot 0.

## Limits

- The selection event is a Blueprint custom event; if `WB_QuickSlots` is replaced by a native HUD,
  either keep the event name or move selection into the native widget.
- No automation test can drive the Blueprint widget without a world/PIE; the real-input screenshots
  are the evidence for this slice.
