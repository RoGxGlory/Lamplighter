# UI-01d — Held half-stack on the inventory cursor (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **101/101**.
Evidence: `inventory-held-before.png`, `inventory-held-after.png`.

## What changed

- Right-clicking an inventory slot with an empty hand now **picks up half the stack** (rounded up)
  onto a cursor-held stack instead of moving it immediately.
- While a stack is held:
  - **left-click** places the whole held stack into the target (empty/same item, up to 64);
  - **right-click** places exactly one item;
  - the held stack has an icon/quantity ghost that follows the cursor every frame;
  - a different-item target is a no-op, and the remainder stays held if the target fills up.
- `UInventoryWidget::ReturnHeldStack` returns the held stack to the quick slots when the panel
  closes (`HideInventory`); overflow becomes a pickup so materials are never lost.
- Starting a drag while holding a stack is ignored; the held-stack gestures own the input.
- The crafting panel keeps its immediate right-click split (CRAFT-01d); the held-cursor mode is
  specific to the full inventory screen for now.

## Verification (real mouse input)

Standalone `-VoxelBenchInventoryDrag` run: planks ×8 in slot 1, cobblestone ×3 in slot 2, inventory
open, window foreground. Win32 input:

1. right-click slot 1 → held 4 (slot 1 keeps 4);
2. left-click slot 3 → places all 4;
3. right-click slot 3 → held 2 (slot 3 keeps 2);
4. right-click slot 4 → places 1;
5. right-click slot 5 → places 1.

`inventory-held-after.png` shows the exact final distribution: slot 1 planks ×4, slot 2
cobblestone ×3, slot 3 planks ×2, slots 4/5 planks ×1, HUD ×4/×3/×2, no ghost (held stack empty).

## Limits

- Clicking a slot with an empty hand does not change the HUD's selected quick slot; selection
  remains driven by the number keys / HUD.
- The held cursor mode is inventory-only; crafting-grid interactions still use click-to-place,
  drag and immediate right-click split.
- No held-item drop-to-world gesture yet (closing returns the stack automatically).
