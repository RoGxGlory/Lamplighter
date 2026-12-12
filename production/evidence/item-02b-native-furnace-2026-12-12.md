# ITEM-02b — Native item furnace interaction (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **98/98**.

## What changed

- `UCraftingSmeltingSystem` gains an **item-mode furnace** state, independent from the legacy
  block-id slots: input/fuel/output item ids, counts, burn remainder and cook progress.
- `LoadItemFurnaceInput/Fuel`, `TickItemFurnace`, `TakeItemFurnaceOutput` and
  `AddItemFurnaceOutput` (restores output the inventory could not accept).
  - Ore → ingot/charcoal via `GetSmeltResultItem` (iron 7→1001, gold 9→1002, log 5→1006,
    coal ore 27→1005).
  - Coal 1005/charcoal 1006/coal ore 27 burn 80 s; log 15 s; planks 10 s.
  - Output-full/different pauses without consuming input; fuel is consumed one unit at a time;
    partial cook progress carries over.
- `AWorldGenerator::Tick` calls `TickItemFurnace` next to the legacy tick.
- `AWorldGenerator::ServiceFurnaceFromInventory(Player, MaxLoad=8)` on Furnace interaction:
  1. takes cooked output into the quick slots (restores leftovers if they are full);
  2. loads up to 8 smeltable ore and 8 fuel from the quick slots, merging with the current
     input/fuel type.
  The legacy `OnFurnaceOpened` broadcast still fires, so the existing Blueprint UI path is intact.
- The legacy block-id furnace tick/tests are unchanged.

## Gameplay loop

1. Mine iron ore and coal (blocks 7 and 27; coal becomes item 1005 when smelted).
2. Interact with a Furnace: ore/coal move into the native item furnace.
3. The furnace cooks one item every 8 s while fuel remains.
4. Interact again to collect Iron Ingots; they stack in the quick slots and persist in save v3.

## Validation

- `Lamplighter.Crafting.ItemFurnace`: load/reject rules, 7.9 s gate, iron ingot output id 1001,
  input consumption, second item on the same fuel, take output, output-full pause.
- Full suite **98/98**.
- Fixed-pose standalone run: no world errors. The native service is additive; the Blueprint
  furnace UI still opens and remains the visual panel until UI-02.

## Remaining

- A proper furnace panel (native or Blueprint migrated to the item API) showing the item-mode
  state; the current panel shows the legacy state.
- Authored ingot/charcoal meshes/icons (provisional block proxies now).
- Containers/view model (ITEM-02), 3×3 crafting grid (CRAFT-01).
