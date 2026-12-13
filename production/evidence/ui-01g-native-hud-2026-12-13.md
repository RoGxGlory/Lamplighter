# UI-01g — Native quick-slot HUD (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **106/106**.
Evidence: `ui-01g-hud-items.png`, `ui-01g-hud-blocks.png`, `ui-01g-hud-inventory.png`.

## What changed

- **Native hotbar**: `UQuickSlotsWidget` builds the Lamplighter hotbar in C++: nine 48 px slots,
  2 px gaps, 24 px bottom inset, a 1 px framed dark plaque, 34 px icons, mono stack counts, a
  2 px sodium selection ring (no glow), the selected item name and the 4 s 1.000 → 1.008 breathing
  scale. Hit-test invisible; no gameplay state.
- **Reflection bridge**: the widget exposes `SelectedID`, `SelectedSlotID`, `ItemImages`,
  `ImageItem1..9`, `Count1..9` and `ItemName`, so `UQuickSlotsInventorySystem` refreshes and
  selects it without changes. `ResolveQuickSlotsWidget` prefers the controller's native HUD.
- **Legacy Blueprint hidden, not deleted**: the native HUD scans the viewport once per second and
  sets `WB_QuickSlots` render opacity to 0. Its input/selection graph keeps ticking; number keys
  1–9 are also bound on the controller through `SetSelectedQuickSlotIndex`.
- **D10 bar removal**: a widget-tree dump (`-VoxelBenchDumpHud`) showed the amber bar is
  `UI_Horror > SafeZone > Overlay > SizeBox > Border > ProgressBar_21`. The native HUD collapses
  `UI_Horror`; the damage vignette remains the only health feedback.
- **Counts**: `AGameplayPlayerController` no longer creates `UQuickSlotCountOverlay`; the native
  HUD draws counts for stacks above one.
- **Name under panels**: the selected name hides while `IsAnyPanelOpen()` (inventory, crafting,
  furnace, container, pause) so it never overlaps a panel.
- **Debug**: `-VoxelBenchDumpHud` logs every viewport widget class and the `WB_HUD`,
  `WB_QuickSlots` and `UI_Horror` child trees.
- **Test**: `Lamplighter.UI.QuickSlotHudContract` verifies the reflection names, the nine-slot
  count and the hit-test-invisible default.

## Runtime layout found by the dump

`WB_HUD_C` contains the reticle, the block tooltip (`BlockName`/`BlockDurability`) and the
legacy hotbar (`ImageItem1..9`, `HighlightImage1..9`) through its nested `WB_QuickSlots` child.
`UI_Horror_C` contains only the amber bar. The native HUD therefore hides `WB_QuickSlots` and
`UI_Horror` but keeps `WB_HUD`'s reticle and tooltip alive for now.

## Visual validation

`ui-01g-hud-items.png` (standalone, 1600×900, inventory closed):

- nine slots with the authored item icons, ×8 counts, slot 3 (diamond) selected with the sodium
  ring and the name **Diamond** above the bar;
- the legacy hotbar and the amber health/stamina bar are gone;
- the legacy block tooltip and the reticle remain.

`ui-01g-hud-blocks.png`: crafting table, furnace, generator (selected), electric lamp, battery,
cable, iron ingot, diamond and coal in the native bar; the name reads **Generator**.

`ui-01g-hud-inventory.png`: the inventory open over the native bar; the selected name is hidden,
the ring still marks diamond, and the panel does not overlap the bar.

## Validation limits

- The bench selects slot 3 through `SetSelectedQuickSlotIndex`, the same function the 1–9 input
  handlers call. The physical key press was not injected in this run; the binding is a direct
  `BindKey` on the controller and should be checked once with a real keyboard during the manual
  route.
- The legacy `WB_QuickSlots` still ticks at opacity 0. Removing it is deferred until its Blueprint
  input graph is ported; ADR-0046 records the trade-off.

## Files

- `Source/Lamplighter/Public/UI/QuickSlotsWidget.h`
- `Source/Lamplighter/Private/UI/QuickSlotsWidget.cpp`
- `Source/Lamplighter/Public/UI/GameplayPlayerController.h`
- `Source/Lamplighter/Private/UI/GameplayPlayerController.cpp`
- `Source/Lamplighter/Private/QuickSlotsInventorySystem.cpp`
- `Source/Lamplighter/Private/VoxelBenchSubsystem.cpp`
- `Source/Lamplighter/Public/VoxelBenchSubsystem.h`
- `Source/Lamplighter/Private/Tests/QuickSlotHudTests.cpp`
- `Docs/architecture/adr-0046-native-hud-over-legacy-blueprint.md`
- `Docs/architecture/README.md`
- `Docs/SYSTEMS_REFERENCE.md` (section 39)

## Remaining

- Native reticle and block tooltip (replace the `WB_HUD` versions), subtitles, light/fuel arc.
- Port/remove the legacy `WB_QuickSlots` input graph, then delete the Blueprint.
- Physical number-key validation in the manual 15-minute route.
