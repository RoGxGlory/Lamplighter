# ITEM-02a — Generic item pickups and non-block drops (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **97/97**.

## What changed

- `ABlockItemPickup` gains an authoritative `int32 ItemID`; `BlockID` becomes the **display/icon
  proxy** (the item's block id, or its provisional `icon_block_id` for non-block items).
- `InitializePickupById(ItemID, Count, Material)`:
  - identity and stack size come from `FItemRegistry`;
  - the mini-cube uses the icon proxy block texture (Iron Ingot → Iron Ore texture for now);
  - the legacy `InitializePickup(BlockID, …)` forwards to it, so all existing spawn sites keep
    working.
- World merge compares `ItemID`, not `BlockID`, so two Iron Ingot piles merge and an Iron Ingot
  never merges with an Iron Ore block.
- The pickup overlap grants through `TryAddItemToPlayerInventoryById`, adding the item id (not the
  proxy block id) to the quick slots.
- `DropItemFromInventory` accepts non-block items: it spawns the pickup by `ItemID`, keeps the
  legacy block row lookup for the HUD, and logs both ids.
- `BeginPlay` initializes from `ItemID` when set, otherwise from the legacy `BlockID`.

## Validation

- `Lamplighter.Items.PickupInitialization`: Iron Ingot 1001 → ItemID 1001, display block 7,
  count/max stack; legacy Stone pickup → ItemID 4, block 4.
- Full suite **97/97**.
- The inventory screenshot from ITEM-01a and the pickup test cover the item identity path; a
  dedicated world screenshot of the mini-cube is left to the art pass.

## Remaining (ITEM-02)

- Item pickup **visuals**: the proxy cube reuses a block texture; authored item meshes/icons are
  needed for the final look.
- Container records/UI (open/close/transfers) and the authoritative container inventory.
- View-model inventory, crafting tab, drag/drop and the legacy HUD restyle.
- Furnace UI wiring to the item-id API (ITEM-01b).
