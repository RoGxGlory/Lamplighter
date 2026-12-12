# ITEM-02f — Non-block items in the legacy quick-slot HUD (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Evidence: `production/evidence/hud-item-1001.png` (standalone, focused, 2560×1440).

## Problem

`UQuickSlotsInventorySystem::RefreshQuickSlotVisual` treated a slot as empty when
`FQuickSlotData.BlockID == 0`. Non-block items (Iron Ingot 1001, Coal 1005, …) always have
`BlockID = 0` because they are not placeable, so the HUD hid their icon and name even when the
slot contained a valid `ItemID`.

## Change

- The slot is now considered filled when `ItemCount > 0` and either `BlockID != 0` or the
  authoritative `ItemID` (read through `GetQuickSlotItemID(SlotIndex - 1)`) is valid.
- The icon resolves through `FItemRegistry::Get().GetIcon(ItemID)` first (including the future
  authored icon path) and falls back to `AChunkActor::GetBlockIconTexture(BlockID)` for blocks.
- The selected-slot name uses the item registry display name when no block row name exists.

## Verification

`-VoxelBenchClearInventory -VoxelBenchGiveItem=1001:8 -VoxelBenchHudShot` captures
`hud-items.png` at frame 120 with Slate/UMG included:

- slot 1 shows the provisional Iron Ingot icon (iron-ore proxy) with the selection frame;
- the label above the hotbar reads **Iron Ingot**;
- the other eight slots stay empty.

The current `WB_QuickSlots` Blueprint contains `ImageItem1..9` but no count text widget
(`ItemCount*`/`TextCount*` are absent from the asset), so the stack count is still not rendered.
That belongs to the UI-01 HUD restyle; the gameplay count remains authoritative in
`FQuickSlotData.ItemCount`.

Full suite: **98/98** (UI-only change, existing item/HUD tests unchanged).
