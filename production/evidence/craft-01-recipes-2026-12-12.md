# CRAFT-01 — Data-driven crafting recipe registry (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **100/100** (`Lamplighter.Crafting.RegistryMatch`, `.RegistryValidation` added).

## Data

`Config/Recipes.json` — 13 validated recipes:

| Id | Station | Type | Output |
| --- | --- | --- | --- |
| planks_from_log | hand | shapeless 1 log | Wood Planks ×4 |
| sticks_from_planks | hand | 2 vertical planks | Stick ×4 |
| crafting_table | hand | 2×2 planks | Crafting Table ×1 |
| torch_from_coal | hand | coal above stick | Torch ×4 |
| torch_from_charcoal | hand | charcoal above stick | Torch ×4 |
| iron_block / gold_block / diamond_block / emerald_block | table | 3×3 material | block ×1 |
| iron/gold ingots, diamonds, emeralds from block | table | shapeless block | material ×9 |

## Model

- `FCraftingRecipe`: id, `ECraftStation` (hand/table), pattern+key or shapeless multiset,
  optional `mirror`, output item/count, ingredient count.
- `FCraftingMatch`: recipe id, output item/count, consumed 3×3 cell indices.
- `FCraftingRecipeRegistry::Get()` loads once; `TryMatch` is pure and never touches the world.
- Shaped patterns are trimmed to their bounding box and matched at any grid offset; shapeless
  recipes require the exact item multiset. Shaped recipes win over shapeless (ingredient count
  descending, id ascending); hand recipes are eligible at both stations, table recipes only at
  the table; extra items prevent a match.
- Validation rejects unknown ids, missing/unused pattern keys, both/neither recipe modes,
  output counts outside 1..64 and duplicate ids. The registry logs loaded/rejected entries.

## Verification

- `Lamplighter.Crafting.RegistryMatch`: shapeless log→planks, vertical sticks, horizontal
  rejection, 2×2 table at origin and offset, 3×3 iron block (table-only), block→ingots, exact
  multiset rejection, coal/charcoal torches, grid-size rejection.
- `Lamplighter.Crafting.RegistryValidation`: mirror opt-in, malformed output/key/mode rejection.
- Standalone `-ExecCmds="mdw.Craft.List,Quit"` logs:
  `Crafting recipes loaded: 13.` and every id/station/output; `Recipe registry: loaded 8 shaped
  and 5 shapeless recipes`.
- Full suite **100/100**.

## Limits

- No UI yet: this is the registry/matching core (CRAFT-01a). The crafting-table panel, slot
  transactions and recipe book are CRAFT-01b; per-furnace persistence is CRAFT-02.
- Recipe balance follows the v1 crafting GDD examples; new recipes are data-only.
