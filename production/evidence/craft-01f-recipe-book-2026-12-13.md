# CRAFT-01f — Recipe book in the crafting table panel (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **102/102** (`RegistryMatch` now covers station filtering and ingredient counts).
Evidence: `recipe-book-before.png`, `recipe-book-filled.png`, `recipe-book-crafted.png`.

## What changed

- `FCraftingRecipe::GetIngredientCounts()` returns item-id/count pairs for shaped and shapeless
  recipes; `FCraftingRecipeRegistry::GetRecipesForStation` returns the recipes valid at a station
  (hand recipes also work at the table); `GetTrimmedPattern` exposes the matcher's trim rule.
- The ÉTABLI panel now has a **RECETTES** column on the left:
  - one row per recipe with the output icon, registry name/count and an ingredient summary;
  - craftable recipes are brighter and sorted first;
  - a **TOUT / FABRICABLES** toggle filters to recipes the quick slots can currently supply;
  - clicking a row returns the current grid, checks the inventory and auto-fills the 3×3 grid
    (shaped patterns at the top-left, shapeless filled sequentially), then leaves FABRIQUER for
    the actual craft;
  - if materials are missing the status says `INGRÉDIENTS MANQUANTS` and the grid is untouched.
- The book refreshes with the inventory signature (and after every grid/craft action), so the
  craftable state follows pickups, crafting and furnace output.

## Verification (real mouse input)

Standalone `-VoxelBenchRecipeBook` run: 8 planks in slot 1, ÉTABLI open, Win32 input:

1. `recipe-book-before.png`: RECETTES list with Crafting Table (4× Wood Planks) and Stick
   (2× Wood Planks) at the top (craftable-first), lower rows dim;
2. click the Crafting Table row → `recipe-book-filled.png`: 2×2 planks in the grid,
   **Crafting Table ×1** preview, FABRIQUER enabled, inventory planks ×4, status
   `RECETTE PLACÉE : Crafting Table`;
3. click FABRIQUER → `recipe-book-crafted.png`: grid empty, inventory planks ×4 + Crafting Table
   ×1, status `FABRIQUÉ : Crafting Table ×1`, FABRIQUER disabled.

The book rows and the HUD count (×4) update immediately after the auto-fill.

## Tests

- `Lamplighter.Crafting.RegistryMatch`: hand list contains only hand recipes and excludes
  table-only recipes; table list contains every recipe; the crafting-table recipe reports one
  ingredient kind (planks ×4).
- Full suite **102/102**.

## Limits

- The book is in the crafting-table panel only; the inventory's portable 2×2 grid still uses
  manual placement.
- No recipe categories/tabs or search field yet; the filter is a single craftable toggle.
- Auto-fill moves ingredients immediately (returned on close/VIDER), matching the existing
  transient-grid rule.
