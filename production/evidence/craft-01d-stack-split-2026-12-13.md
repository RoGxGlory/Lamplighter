# CRAFT-01d — Right-click stack splitting (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **101/101** (`QuickSlotRemoval` now covers `GetStackSplitCount`).
Evidence: `craft-split-before.png`, `craft-split-after.png`.

## What changed

- `UQuickSlotsInventorySystem::GetStackSplitCount(Count)` is the single split rule: half the
  stack, rounded **up**, minimum 1 for a non-empty stack (1→1, 2→1, 3→2, 7→4, 64→32, 0→0).
- `UCraftSlotWidget` handles the right mouse button: it forwards to
  `UCraftingWidget::HandleSlotRightClicked` without starting a drag or a capture.
- Right-click a **quick slot**: move `GetStackSplitCount` from that exact slot into the first
  empty grid cell, or merge into a matching cell with room; when the grid is full the status says
  `GRILLE PLEINE`.
- Right-click a **grid cell**: return half the cell stack to the quick slots (any slot), keep the
  remainder in the cell; a full inventory says `INVENTAIRE PLEIN` and changes nothing.
- Status feedback: `MOITIÉ PLACÉE : ×N` / `MOITIÉ RENDUE : ×N`.

## Verification (real mouse input)

Standalone `-VoxelBenchCraftSplit` run with 7 planks in slot 1, window foreground, Win32
right-click on the slot:

- `craft-split-before.png`: inventory planks ×7, grid empty, HUD ×7.
- `craft-split-after.png`: grid cell 1 shows planks ×4, inventory keeps planks ×3, HUD ×3,
  status **MOITIÉ PLACÉE : ×4**.

The running benchmark clock and screenshot prove the actual right-button path, not only a direct
method call.

## Tests

- `GetStackSplitCount`: 0→0, 1→1, 2→1, 3→2, 7→4, 64→32.
- Existing slot-specific removal tests still pass; full suite **101/101**.

## Limits

- Right-click always acts immediately (no "held half-stack" cursor mode like Minecraft).
- Splitting into the grid prefers an empty cell, then a matching partial stack; it does not
  choose a recipe-aware cell.
