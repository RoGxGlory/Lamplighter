# ITEM-01b — Item-id smelting recipes and API (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **96/96**.

## What changed

- **Item-id recipe table** on `UCraftingSmeltingSystem`:
  - Iron Ore 7 → **Iron Ingot 1001**
  - Gold Ore 9 → **Gold Ingot 1002**
  - Wood Log 5 → **Charcoal 1006**
  - Coal Ore 27 → **Coal 1005**
  - Sand 18 → Glass 21
  - Cobblestone 3 → Stone 4
- **Fuel by item id**: Coal 1005 / Charcoal 1006 / Coal Ore 27 = 80 s; Wood Log 5 = 15 s;
  Wood Planks 6 = 10 s.
- Pure helpers `GetSmeltResultItem`, `GetFuelBurnSecondsItem`, `IsValidFuelItem`.
- One-shot `SmeltItemById(InputItemID, FuelItemID, OutItemID, Message)`, which uses the same burn
  timer/cook time as the legacy path and returns registry ids.
- `AWorldGenerator::SmeltItemById` wrapper (BlueprintCallable) and debug command
  `mdw.Smelt <inputItemId> <fuelItemId>`; the command adds the output to the quick slots.
- **The legacy block-id furnace path is unchanged** (`GetSmeltResult`, `SmeltItem`, slot tick and
  tests), so existing Blueprint HUD nodes keep working. Wiring the furnace UI to the item API is
  the remaining ITEM-01b task.

## Why the split

The furnace interaction is Blueprint-driven and the C++ slot tick is still block-id based. Changing
its output in place would break the existing Blueprint HUD without a UI migration. The item API and
recipe data are additive and testable now; the BP migration can switch one call site at a time.

## Validation

- `Lamplighter.Crafting.ItemIdRecipes`: every mapping, fuel durations, two consecutive smelts on
  one fuel unit, invalid input clears the output.
- Existing `RecipeAndFuelTable`, `FurnaceTimeGate`, `FurnacePausesWhenOutputFull`,
  `FurnaceCarriesPartialBurn` still pass (legacy behavior untouched).
- Full suite **96/96**.
- Manual: `mdw.Smelt 7 1005` logs “Smelted item 7 into item 1001” and stores an Iron Ingot.

## Remaining

- Furnace UI/Blueprint call sites: switch `LoadFurnaceInput/Fuel` and `TakeFurnaceOutput` to the
  item-id variants; add the native furnace panel.
- 3×3 crafting grid and stick/plank recipes (CRAFT-01).
- Item pickup/drop, containers and the view model (ITEM-02).
