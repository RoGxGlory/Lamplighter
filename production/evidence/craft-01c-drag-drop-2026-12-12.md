# CRAFT-01c — Real drag/drop between inventory and crafting grid (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **101/101** (`QuickSlotRemoval` extended with slot-specific removal).
Evidence: `craft-drag-before.png`, `craft-drag-mid.png`, `craft-drag-after.png`.

## What changed

- `UCraftSlotWidget` replaces the click-only proxy:
  - press captures the mouse; a move beyond 6 px starts a drag, a release without movement is a
    normal click (place/return one unit);
  - hover/press colors are applied to the slot frame.
- `UCraftingWidget` owns a manual drag state and a floating 52×52 ghost (icon + count) that
  follows the cursor. Dropping resolves the target from the cached geometry of the 18 slots,
  with no reliance on the UMG drag manager.
- Transfers:
  - quick slot → grid: move the whole stack (merge up to 64);
  - grid → quick slot: move the whole stack into the empty/same target slot, or any slot when
    the target holds a different item; the remainder stays in the grid;
  - grid → grid: move/merge;
  - quick slot → quick slot: move to an empty slot, merge the same item, or swap two stacks.
- `UQuickSlotsInventorySystem` gains `RemoveItemFromPlayerInventorySlot` (drag source must be the
  actual slot) and `RefreshPlayerQuickSlotHud` (direct `SetQuickSlotData` writes).
- The panel's 0.5 s refresh is skipped while dragging and only rebuilds when the inventory
  signature changes, so the widget under the cursor is never destroyed mid-drag.
- `ShowCraftingTable` focuses `FABRIQUER` (a focusable widget) instead of the root canvas.

## Verification (real mouse input)

A standalone run (`-VoxelBenchCraftDrag`, 8 planks + 3 cobblestone) was driven with Win32
`SetCursorPos`/`mouse_event` while the window stayed foreground:

1. **Inventory → grid**: drag slot 1 (planks ×8) to grid cell 2; the cell shows planks ×8 and the
   inventory slot empties (`craft-drag-before.png` → after the first drag).
2. **Grid → inventory**: drag the grid stack back to slot 1; the grid empties and the slot
   returns to planks ×8 (`craft-drag-mid.png`).
3. **Inventory ↔ inventory**: drag slot 1 (planks) onto slot 2 (cobblestone); the stacks swap —
   cobblestone ×3 in slot 1, planks ×8 in slot 2, HUD counts ×3/×8 (`craft-drag-after.png`).

The screenshots also show the grid counts and the new HUD count overlay.

- `Lamplighter.Items.QuickSlotRemoval` now covers slot-specific removal: only the requested slot
  changes, wrong items remove nothing, counts clamp to the stack and empty slots are no-ops.
- Full suite **101/101**.

## Limits

- Drag moves the whole stack; right-click split / shift-click half-stack is future polish.
- The inventory screen (`UInventoryWidget`) itself remains read-only; drag reordering happens in
  the crafting panel's inventory row. Extending the same slot widget to the full inventory screen
  is the natural UI-01 follow-up.
- The manual drag path is validated with real Win32 input in standalone; automation covers the
  underlying inventory removal but not synthetic mouse events.
