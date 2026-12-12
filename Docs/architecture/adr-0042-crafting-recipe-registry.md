# ADR-0042: Crafting recipes are JSON data matched by a pure trimmed-shape registry

## Status
Accepted

## Date
2026-12-12

## References
- `Config/Recipes.json`
- `Source/Lamplighter/Public/Crafting/CraftingRecipeRegistry.h`
- `Source/Lamplighter/Private/Crafting/CraftingRecipeRegistry.cpp`
- `Source/Lamplighter/Private/Tests/CraftingRecipeTests.cpp`
- `design/gdd/crafting-smelting.md`
- `production/evidence/craft-01-recipes-2026-12-12.md`

## Context

The crafting GDD requires a 3×3 table grid with shaped and shapeless recipes, exact ingredient
consumption and shaped-over-shapeless priority. The existing `UCraftingSmeltingSystem` only had a
block-id furnace table: no grid matching, no non-block ingredients, no data file. ITEM-01 added
stable item ids (blocks 1..255, non-block 1000+) and JSON item definitions.

A first crafting slice must not depend on a UI, so the matching core has to be pure, testable and
loadable from a text file in both editor and packaged builds.

## Decision

1. **Recipes live in `Config/Recipes.json`.** Each entry has `id`, `station` (`hand`/`table`),
   either `pattern` + `key` or `shapeless`, `output {item,count}` and optional `mirror`.
2. **Ids are the stable item ids from `FItemRegistry`.** No separate recipe-item table; validation
   checks that every ingredient and output exists.
3. **Shaped matching trims the pattern and the grid to their non-empty bounding box**, then
   requires equal dimensions and exact cells (spaces must be empty). This makes placement at any
   offset free. Mirroring is rejected unless the recipe opts in.
4. **Shapeless matching compares the exact item multiset.** Extra items prevent a match; the
   registry returns the cells to consume so callers cannot accidentally eat unmatched items.
5. **Priority**: shaped recipes first (ingredient count descending, id ascending), then shapeless.
   Hand recipes are eligible at both stations; table recipes only at the table.
6. **Validation is strict and logged**: unique id, known items, output 1..64, 1..3 pattern rows
   and columns, every used character keyed and every key used, exactly one recipe mode.
7. **The registry is pure and world-free.** `TryMatch` only reads a 3×3 `TArray<int32>`; the UI or
   inventory transaction owns consumption. `mdw.Craft.List` exposes the loaded catalog.

## Alternatives Considered

- **DataTable asset (`DT_Recipes`).** Rejected for this slice: authoring a binary asset from code
  is awkward and the project already uses JSON for items. A DataTable importer can read the same
  schema later.
- **Per-recipe actor/Blueprint.** Rejected: recipe logic is data, not content wiring; Blueprints
  would duplicate validation and block automation tests.
- **Offset tables precomputed in the JSON.** Rejected: trimming at match time keeps the data
  authored as a readable shape and handles any offset without extra fields.
- **Consume inside `TryMatch`.** Rejected: matching must be pure and callable from UI previews;
  the caller applies `MatchedCells` to the grid counts.

## Consequences

### Positive

- Recipes are hot-editable JSON and validated on load with actionable logs.
- The matching core is covered by automation without a world or UI.
- The same registry can serve the 2×2 hand grid, the 3×3 table and future recipe book/preview.
- Stable item ids mean no save or asset migration when recipes change.

### Negative / limits

- No crafting-table panel or slot transaction yet (CRAFT-01b); no recipe book.
- Strict exact-shape matching (no rotations) until a recipe opts into mirror; rotations would need
  a new flag and tests.
- The registry loads from `Config/`, so packaged builds must ship `Recipes.json` alongside
  `Items.json`; content validation is limited to the logged summary.

## Migration Plan

- CRAFT-01b builds the 3×3 panel and applies `FCraftingMatch::MatchedCells` to the grid counts.
- CRAFT-02 adds per-furnace saved state; smelting remains in `UCraftingSmeltingSystem` and does not
  go through this registry.
- A future DataTable importer can translate the same fields; the JSON stays the source of truth
  until then.

## Validation Criteria

- `Lamplighter.Crafting.RegistryMatch` and `.RegistryValidation` pass.
- Standalone `mdw.Craft.List` reports 13 recipes (8 shaped, 5 shapeless) from `Config/Recipes.json`.
- Full suite green at **100/100** (2026-12-12).

## Related Decisions

- ADR-0040 owns the stable item ids and `FItemRegistry`.
- The crafting GDD owns the recipe catalogue and the shaped-over-shapeless priority.
