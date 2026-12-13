# UI layout validation — 21:9 and 4:3 (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Evidence: `ui-craft-21x9.png`, `ui-craft-4x3.png`, `ui-inventory-21x9.png`,
`ui-inventory-4x3.png`.

## Scope

The project UI rule requires 16:9, 21:9 and 4:3 verification. 16:9 remains covered by the
ÉTABLI/inventory/furnace/container screenshots; this pass checks the two new panels with the
recipe book at:

- **21:9** — 2560×1080 (`run_21x9_recipe_book.bat`, `run_21x9_inventory_craft.bat`);
- **4:3** — 1600×1200 (`run_4x3_recipe_book.bat`, `run_4x3_inventory_craft.bat`).

## Result

- **ÉTABLI 3×3**: centered, full width (~1320 px at 2560, ~1320 at 1600? scaled by UMG), the
  recipe list, grid, output and FABRIQUER are all visible; the book scrolls when the list is
  taller than its 300 px viewport. No clipped title, buttons or inventory row.
- **Inventory 2×2 + recipe book**: centered, the nine quick slots, vitals, portable grid, output,
  FABRIQUER and hand recipe list are all reachable; the book scrolls at 4:3. The panel stays
  above the hotbar.
- **HUD**: quick slots stay bottom-centered and the count overlay remains aligned at both aspect
  ratios.
- No text overflow in the tested labels (`Crafting Table ×1`, `4× Wood Planks`, `FABRIQUER`,
  `RECETTES`, `FABRICABLES`).

## Notes

- The book viewport is fixed (250×300 in the table, 560×170 in the inventory) and scrolls
  vertically; this is the intended behavior on short viewports.
- 32:9/ultrawide and Steam Deck safe zones are not part of this pass.
