# ITEM-01a — Item registry, item-id quick slots and save v3 (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **95/95** (3 new item/save tests).
UI evidence: `production/evidence/item-01-inventory.png`.

## Problem

The quick slots stored a `uint8 BlockID`. Ingots, charcoal, sticks and future items have no
block id, so the inventory could not represent them, the save format could not persist them and
the UI had no name/icon source.

## Change

1. **`FItemRegistry`** (`Items/ItemRegistry.h/.cpp`) loads `Config/Items.json` once.
   - Item ids 1..255 mirror block ids; non-block items start at 1000.
   - `FItemDefinition`: stable id, key, display name, max stack, block id, provisional
     icon-block id, future icon path.
   - Block rows are synthesized from `EBlockType`; JSON adds/overrides rows. Duplicate ids/keys
     are rejected and logged.
   - `GetBlockID`, `GetMaxStack`, `GetDisplayName`, `GetIcon` (provisional block texture or future
     asset path), `GetAllItemIDs`.
2. **Quick slots** (`FQuickSlotData`) gain `int32 ItemID`; the legacy `uint8 BlockID` stays as a
   mirror for the Blueprint HUD and placement. `NormalizeQuickSlot` keeps both consistent at every
   read/write; stack merge/compare uses `ItemID`. `TryAddItemToPlayerInventoryById` is the new
   path; the block-id function forwards to it. `GetQuickSlotItemID` is exposed.
3. **Save v3**: `FSavedQuickSlot` stores `int32 ItemID`; v1/v2 files are still read (their
   `BlockID` becomes `ItemID`). New saves are version 3. The layout comment and truncation checks
   are updated.
4. **UI**: the native inventory resolves the icon and selected name from the registry (block icon
   fallback). Screenshot: slot 1 selected, iron-ore proxy icon, ×5, **"Iron Ingot"**.
5. **Debug**: `mdw.Items.Give <itemId> [count]` grants an item to the quick slots. Bench hooks
   `-VoxelBenchGiveItem=id:count`, `-VoxelBenchClearInventory`, `-VoxelBenchOpenInventory` and the
   `ToggleInventory` console command support the screenshot/regression path.

## Not in this slice

- Smelting/crafting still exchange block ids; recipes producing ingots/charcoal are ITEM-01b.
- Non-block items cannot be dropped (a block pickup cannot carry them); guard logs and returns
  false until ITEM-02's item pickup.
- The legacy Blueprint HUD shows block items only (its `BlockID` mirror is 0 for items). The native
  inventory is the item-aware UI; HUD restyle/ITEM-02 view model remains.
- Containers/loot tables are still block-id based.

## Validation

- `Lamplighter.Items.Registry`: JSON rows, block mapping, key lookup, 38+ ids.
- `Lamplighter.Items.QuickSlotItemID`: item id survives writes, block mirror resolved, ghost
  clearing, non-block mirror 0.
- `Lamplighter.Save.QuickSlotItemID`: v3 round-trip of a non-block item (1001 ×5).
- `Lamplighter.Save.WorldStateRoundTrip` now checks `ItemID` for all nine slots.
- Suite **95/95**.
- Screenshot: `production/evidence/item-01-inventory.png` (inventory open, Iron Ingot selected).

## Files

- `Config/Items.json`
- `Source/Lamplighter/Public/Items/ItemRegistry.h`, `Private/Items/ItemRegistry.cpp`
- `Source/Lamplighter/Public/QuickSlotsInventorySystem.h`,
  `Private/QuickSlotsInventorySystem.cpp`
- `Source/Lamplighter/Public/World/WorldSaveSystem.h`, `Private/World/WorldSaveSystem.cpp`
- `Source/Lamplighter/Private/WorldGenerator.cpp` (load/save, give command)
- `Source/Lamplighter/Private/UI/InventoryWidget.cpp`
- `Source/Lamplighter/Private/UI/GameplayPlayerController.cpp` (`ToggleInventory` exec)
- `Source/Lamplighter/Lamplighter.Build.cs` (`Json`)
- `Source/Lamplighter/Private/VoxelBenchSubsystem.cpp` / `Public/VoxelBenchSubsystem.h`
- Tests: `Private/Tests/ItemRegistryTests.cpp`, `Private/Tests/WorldSaveTests.cpp`
