# ADR-0047: Native reticle and block tooltip replace WB_HUD

## Status
Accepted

## Date
2026-12-13

## References
- `Source/Lamplighter/Public/UI/ReticleWidget.h`
- `Source/Lamplighter/Private/UI/ReticleWidget.cpp`
- `Source/Lamplighter/Public/UI/GameplayPlayerController.h`
- `Source/Lamplighter/Private/UI/GameplayPlayerController.cpp`
- `Source/Lamplighter/Public/WorldGenerator.h` (`TraceForBlock`, `GetBlockDurability`)
- `design/ui/ui-direction.md` §3.6
- `production/evidence/ui-01h-native-reticle-tooltip-2026-12-13.md`

## Context

After UI-01g the hotbar and the health/stamina bar were native, but `WB_HUD` still drew the last
visible legacy elements: the reticle and the large block tooltip at the top of the screen. The UI
direction specifies a **4 px dot with a 1 px dark outline**, a block tooltip **8 px above the
crosshair, 120 ms dwell, 150 ms fade, max 260 px, mono 12 px**, and no bare text over the world
without a scrim of at least 70 % `#0B0E11`.

The legacy tooltip is a Blueprint widget group with generic names (`ScaleBox_4`, `SizeBox_72`,
`Overlay_139`, `BlockName`, `BlockDurability`), so hiding only the tooltip is ambiguous. The
widget-tree dump (`-VoxelBenchDumpHud`) showed `WB_HUD` contains only the reticle, the block
tooltip, the selected item name and the nested `WB_QuickSlots` — all now covered natively.

## Decision

1. **`UReticleWidget` owns the reticle and the block tooltip.** A 6 px `Void` box with a 4 px
   `Bone` child gives the 4 px dot + 1 px outline. The tooltip is a 1 px `Raised` edge, an 88 %
   `Void` scrim, a 24 px block icon, the block name in mono 12 `Bone` and the durability in mono 10
   `Bone * 0.62`, capped at 260 px and positioned 14 px above the reticle centre.
2. **Trace at 10 Hz through the gameplay API.** `AWorldGenerator::TraceForBlock` with the player
   camera and 500 cm reach gives the block; `FBlockHelpers::GetBlockDisplayName` gives the name,
   and a new public `AWorldGenerator::GetBlockDurability` wraps the private
   `GetBlockDurabilityFromTable`. The icon comes from `AChunkActor::GetBlockIconTexture`, so
   crafted blocks show the authored icons.
3. **Dwell and fade.** The tooltip waits 120 ms on a stable target (a change resets the dwell) and
   fades over 150 ms with `FInterpConstantTo`. It hides immediately while any interactive panel is
   open (`AGameplayPlayerController::IsAnyPanelOpen`), so it never floats over the inventory.
4. **Hide `WB_HUD`.** The native HUD scan now sets `WB_HUD` (and its `WB_QuickSlots` child) render
   opacity to 0 instead of only the hotbar. The Blueprint stays alive for any input graph it owns;
   all visible HUD elements are native.
5. **Contract test.** `Lamplighter.UI.ReticleHudContract` checks the class and its hit-test-invisible
   default; the visual behaviour is validated by the standalone galleries.

## Alternatives Considered

- **Restyle the Blueprint tooltip.** Rejected: the widget names are generic and its layout is not
  addressable safely from C++; iteration would require editing the Blueprint for every tweak.
- **Hide only `BlockName`/`BlockDurability`.** Rejected: the background/scrim would remain and
  there is no stable parent name to hide (the dump shows duplicated generic names).
- **Trace every frame.** Rejected: a camera line trace per frame is unnecessary for a tooltip;
  10 Hz is visually identical with the 120 ms dwell.
- **Keep the reticle in `WB_HUD` and only replace the tooltip.** Rejected: the reticle is a 4 px
  dot with the same style tokens; leaving a Blueprint reticle would keep the legacy HUD alive for
  one pixel and split ownership of the crosshair.

## Consequences

### Positive
- The whole visible HUD is native and matches the Lamplighter panel language: hotbar, reticle,
  block tooltip, damage vignette, no health bar.
- The tooltip reads the same trace/block data as mining and placement, so it cannot drift from
  gameplay.
- Crafted/power blocks use the authored icons in the tooltip.
- `WB_HUD` is invisible but still available for any Blueprint input/selection logic until ported.

### Negative
- A 10 Hz camera trace plus a tooltip refresh; negligible against the frame budget but measurable
  in a micro-profile if the HUD ever becomes hot.
- The legacy `WB_HUD` still ticks at opacity 0; removing it is deferred until its Blueprint input
  graph is ported (same trade-off as ADR-0046).
- The crosshair fade after 3 s without an interactable, the light/fuel arc and subtitles are not
  implemented yet; they are follow-ups, not regressions of this decision.

## Validation Criteria
- Standalone galleries show the 4 px reticle, the compact tooltip above it with icon/name/durability,
  the tooltip hidden under the inventory, and no legacy HUD (`ui-01h-hud-items.png`,
  `ui-01h-hud-blocks.png`, `ui-01h-hud-inventory.png`).
- `Lamplighter.UI.ReticleHudContract` passes.
- Suite **107/107** on 2026-12-13.

## Related Decisions
- ADR-0046 (native quick-slot HUD) — the hotbar half of the same replacement.
- ADR-0033 (inventory UI) — the panel language the tooltip follows.
