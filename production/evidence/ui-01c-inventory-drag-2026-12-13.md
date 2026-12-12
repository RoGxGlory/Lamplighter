# UI-01c — Drag/swap and half-split in the full inventory screen (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **101/101**.
Evidence: `inventory-drag-before.png`, `inventory-drag-after.png`.

## What changed

- `UInventorySlotWidget` replaces the read-only border/icon/count trio of each of the nine quick
  slots. It draws the stack and forwards left-click/drag/right-click to `UInventoryWidget`.
- `UInventoryWidget` is no longer read-only:
  - **drag slot → slot** moves to an empty slot, merges the same item up to 64, or swaps two
    different stacks;
  - **right-click slot** moves half the stack (rounded up, `GetStackSplitCount`) into the first
    empty slot;
  - a floating icon/count ghost follows the cursor; the panel refreshes in place (no widget
    rebuild while dragging, so the hovered slot is never destroyed mid-drag).
- `SetStack` updates the existing widgets (icon, count, selected sodium frame) and keeps the
  state/vitals/selected-name sections unchanged.
- Hint text now explains the two gestures: `Glisser pour échanger · clic droit : moitié`.

## Verification (real mouse input)

Standalone `-VoxelBenchInventoryDrag` run: 8 planks in slot 1, 3 cobblestone in slot 2, inventory
open, window foreground. Win32 input drove:

1. **drag slot 1 → slot 2** (planks onto cobblestone) → the stacks swap;
2. **right-click slot 2** (now planks ×8) → half splits into slot 3.

`inventory-drag-before.png`: slot 1 planks ×8, slot 2 cobblestone ×3, HUD ×8/×3.
`inventory-drag-after.png`: slot 1 cobblestone ×3, slot 2 planks ×4, slot 3 planks ×4, HUD
×3/×4/×4, `SELECTED Cobblestone`.

The selected border, counts and HUD overlay all follow the changes immediately.

## Tests

- `Lamplighter.Items.QuickSlotRemoval` covers `GetStackSplitCount` and slot-specific removal.
- Full suite **101/101**; no new automation test could exercise synthetic mouse events, so the
  three real-input screenshots are the UI evidence.

## Limits

- Drag moves the whole stack; the held-half cursor mode is still not implemented (right-click acts
  immediately).
- The panel still selects the active slot through the HUD number keys; clicking a slot does not
  change the selected quick slot.
