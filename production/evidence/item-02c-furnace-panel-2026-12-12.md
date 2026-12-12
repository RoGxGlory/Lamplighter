# ITEM-02c — Native furnace panel (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **98/98**.
UI evidence: `production/evidence/furnace-panel.png`.

## What changed

- `UFurnaceWidget` (native UMG, built in C++ with the Lamplighter UI style):
  - title **FOURNAGE**, rows **MINERAI / CARBURANT / SORTIE** with registry names and counts,
  - cook progress bar, flame countdown/status,
  - **RÉCUPÉRER** (collect output; also tops up ore/fuel from the quick slots through
    `ServiceFurnaceFromInventory`) and **FERMER** (restore game input).
  - Refreshes at 4 Hz while visible; no gameplay state is owned by the widget.
- `AGameplayPlayerController` creates the panel at viewport Z 45, collapsed; `GetFurnaceWidget`.
- Furnace interaction now services the inventory (load/collect) **and opens the native panel**;
  the legacy `OnFurnaceOpened` broadcast is kept for Blueprint compatibility.
- Bench hook `-VoxelBenchFurnaceTest`: grants iron ore 8 + coal 8, services the furnace, opens the
  panel and requests a `furnace-panel` screenshot with UI at frame 200.

## Screenshot

`furnace-panel.png` (standalone, fixed pose, focused) shows:

- FIELD KIT / FOURNAGE
- MINERAI: Iron Ore ×8
- CARBURANT: Coal ×7 (one fuel unit consumed for the first cook)
- SORTIE: VIDE (first cook still in progress)
- FLAMME 79 s · FOURNAISE ACTIVE
- RÉCUPÉRER / FERMER

The panel is centered over the game, with the legacy quick-slot HUD still visible at the bottom.

## Validation

- Full suite **98/98**.
- Screenshot captured from the standalone run with Slate UI included (`bInShowUI=true`).
- The legacy Blueprint furnace panel still receives `OnFurnaceOpened`; the native panel is the
  item-aware UI. If both open in a given HUD, the Blueprint one can be unbound during UI-02.

## Remaining

- Container records/UI and the item view model/drag-drop (ITEM-02d).
- Authored item/furnace art and localization for the panel labels.
- 15-minute acceptance soak.
