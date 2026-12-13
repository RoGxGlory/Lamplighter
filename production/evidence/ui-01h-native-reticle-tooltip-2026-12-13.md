# UI-01h — Native reticle and block tooltip (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **107/107**.
Evidence: `ui-01h-hud-items.png`, `ui-01h-hud-blocks.png`, `ui-01h-hud-inventory.png`.

## What changed

- **`UReticleWidget`**: a 6 px `Void` box with a 4 px `Bone` child gives the design's 4 px dot
  with a 1 px dark outline. The block tooltip is a 1 px `Raised` edge, an 88 % `Void` scrim, a
  24 px block icon, the name in mono 12 `Bone` and the durability in mono 10 `Bone * 0.62`,
  capped at 260 px and placed 14 px above the dot.
- **Data**: a 10 Hz `AWorldGenerator::TraceForBlock` with the player camera (500 cm) resolves the
  block; `FBlockHelpers::GetBlockDisplayName` the name; the new public
  `AWorldGenerator::GetBlockDurability` wraps `GetBlockDurabilityFromTable`; the icon uses
  `AChunkActor::GetBlockIconTexture`, so crafted/power blocks show the authored icons.
- **Behaviour**: 120 ms dwell on a stable target (a target change resets it), 150 ms fade with
  `FInterpConstantTo`, immediate hide while `AGameplayPlayerController::IsAnyPanelOpen()`.
- **Legacy HUD retired**: the native HUD scan now hides `WB_HUD` (and its `WB_QuickSlots` child) at
  render opacity 0 instead of only the hotbar. The Blueprint stays alive for any input graph it
  owns; every visible HUD element is native. `UI_Horror`'s bar stays collapsed per D10.
- **Test**: `Lamplighter.UI.ReticleHudContract` checks the class and its hit-test-invisible default.

## Visual validation

`ui-01h-hud-items.png` (standalone, 1600×900, inventory closed): the 4 px reticle at centre, the
compact **Grass / Durability: 1** tooltip with its icon above it, the native hotbar with the diamond
selected and the name **Diamond**, and no legacy HUD (no big top panel, no amber bar, no stone
hotbar).

`ui-01h-hud-blocks.png`: same reticle/tooltip over grass; the native hotbar shows crafting table,
furnace, generator (selected), electric lamp, battery, cable, iron ingot, diamond and coal.

`ui-01h-hud-inventory.png`: inventory open; the tooltip and selected name are hidden, the native
hotbar stays at the bottom with the diamond ring, and no legacy widget is visible.

The HUD-only screenshot is captured at frame 300 because the tooltip waits 120 ms and fades over
150 ms after the inventory closes at frame 220; the earlier frame-240 capture caught it mid-fade.

## Validation limits

- The physical number-key and mouse-look interactions were not injected; the galleries drive the
  same selection function and the same camera trace. Run the manual 15-minute route once with a
  real keyboard to confirm the feel.
- The crosshair fade after 3 s without an interactable, the light/fuel arc and subtitles are not
  implemented; they are follow-ups (UI-01i), not regressions.

## Files

- `Source/Lamplighter/Public/UI/ReticleWidget.h`
- `Source/Lamplighter/Private/UI/ReticleWidget.cpp`
- `Source/Lamplighter/Public/UI/GameplayPlayerController.h`
- `Source/Lamplighter/Private/UI/GameplayPlayerController.cpp`
- `Source/Lamplighter/Public/WorldGenerator.h`
- `Source/Lamplighter/Private/WorldGenerator.cpp`
- `Source/Lamplighter/Private/UI/QuickSlotsWidget.cpp`
- `Source/Lamplighter/Private/VoxelBenchSubsystem.cpp`
- `Source/Lamplighter/Private/Tests/QuickSlotHudTests.cpp`
- `Docs/architecture/adr-0047-native-reticle-block-tooltip.md`
- `Docs/architecture/README.md`
- `Docs/SYSTEMS_REFERENCE.md` (section 40)

## Remaining

- Crosshair fade after 3 s without an interactable, light/fuel arc, subtitles (UI-01i).
- Port/remove the legacy `WB_HUD` and `WB_QuickSlots` input graphs, then delete both Blueprints.
- Physical keyboard validation in the manual 15-minute route.

## Performance

Fixed-pose 1440p A/B with mobs disabled: HUD on 6.94 / 7.57 / 7.94 ms vs HUD off
7.00 / 7.69 / 8.40 ms; GameThread +0.25 ms p50 / +0.47 ms p95, frame time unchanged because the
1440p frame is GPU-bound. The full attribution and the two 15-minute HUD soaks are in
`production/evidence/hud-performance-ab-2026-12-13.md`.
