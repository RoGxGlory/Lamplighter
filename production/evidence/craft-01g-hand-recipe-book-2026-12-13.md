# CRAFT-01g — Recipe book in the portable 2×2 craft (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **102/102**.
Evidence: `inventory-book-before.png`, `inventory-book-grid.png`, `inventory-book-after.png`.

## What changed

- Extracted the recipe list into a reusable native **`URecipeBookWidget`**: station + filter +
  scroll list, craftable-first ordering, output icon/name/count and ingredient summary. It
  broadcasts `OnRecipeChosen`; the host owns auto-fill and the grid.
- The ÉTABLI 3×3 panel now hosts that shared widget (same UI as before, less duplicated code).
- The inventory's **ÉTABLI PORTATIF · 2×2** section now has the same recipe book, configured for
  `ECraftStation::Hand` (planks, sticks, torches, crafting table):
  - `UInventoryWidget::SelectHandRecipe` returns the current 2×2 grid, checks the quick slots and
    fills the 2×2 (trimmed shape at the top-left, shapeless in sequence);
  - FABRIQUER then crafts normally; closing still returns the grid and the held stack.
- The book refreshes on the first build (fixes an empty initial list) and whenever the inventory
  signature changes; hand-grid actions refresh it immediately.

## Verification (real mouse input)

Standalone `-VoxelBenchInventoryCraft` run: 8 planks, inventory open, Win32 input:

1. `inventory-book-before.png`: RECETTES list in the portable section, Crafting Table (4 planks)
   and Stick (2 planks) first, Wood Planks/Torch dim below;
2. click the Crafting Table row → `inventory-book-grid.png`: 2×2 planks, **Crafting Table ×1**
   preview, FABRIQUER enabled, inventory planks ×4;
3. click FABRIQUER → `inventory-book-after.png`: grid empty, inventory planks ×4 + Crafting Table
   ×1, FABRIQUER disabled, book rows still present.

The 3×3 ÉTABLI book was re-validated after the refactor (same auto-fill/craft flow).

## Limits

- The shared book currently shows one flat list per station; no categories/search.
- The filter is the same TOUT/FABRICABLES toggle.
- Auto-fill still returns the grid before checking materials; closing returns everything.
