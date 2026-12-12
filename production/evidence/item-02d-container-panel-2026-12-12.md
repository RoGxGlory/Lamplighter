# ITEM-02d — Native container panel (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **98/98**.
UI evidence: `production/evidence/container-panel.png`.

## What changed

- `UPOIWorldSubsystem::GetContainerContentsAtVoxel` reads an authored chapel container's contents
  without looting it; `TryLootContainerAtVoxel` still performs the one-time loot.
- `AWorldGenerator::LootPOIContainerAtVoxel` centralises the loot + `OnPOIContainerLooted`
  broadcast; the interaction and the widget both use it.
- Barrel interaction:
  - queries the container contents and opens the native panel when available;
  - a headless fallback still loots immediately so PIE/automation/old HUD paths keep working.
- `UContainerWidget` (native UMG):
  - kicker **CHAPELLE ABANDONNÉE**, title from the container id (RELIQUAIRE, CACHE DE BOUGIES,
    BUREAU DE LA SACRISTIE, JOURNAL), subtitle **CONTENEUR**;
  - one row per stack with block icon, registry name and count;
  - **TOUT PRENDRE** (one-time loot through the existing POI path, then close) and **FERMER**;
  - evidence containers with no stacks show **PREUVE — 10 XP** and Take All grants the XP.
- `AGameplayPlayerController` creates the panel at viewport Z 44, collapsed; `GetContainerWidget`.
- Bench hook `-VoxelBenchContainerTest` opens the panel with the Reliquary sample contents and
  requests a UI screenshot at frame 200.

## Screenshot

`container-panel.png` (standalone, fixed pose, focused) shows:

- CHAPELLE ABANDONNÉE / RELIQUAIRE / CONTENEUR
- Diamond Ore ×1, Diamond Block ×2, Torch ×6 with icons
- BUTIN UNIQUE — LE CONTENEUR RESTERA VIDE
- TOUT PRENDRE / FERMER

## Validation

- Full suite **98/98**.
- The loot path itself is the existing `TryLootContainerAtVoxel` (covered by
  `Lamplighter.POI.ContainerLookup` and save round-trips); the panel is a presentation layer.
- The interaction uses the real voxel/contents; the bench screenshot uses sample stacks because it
  does not stand in a chapel.

## Remaining (ITEM-02e)

- Per-stack take/leave and remaining-contents persistence (the current interaction is take-all).
- Container records for chests beyond the chapel, view model/drag-drop and the legacy HUD restyle.
- Authored container art and localization of the panel labels.
