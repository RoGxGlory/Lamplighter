# ADR-0046: Native quick-slot HUD over the legacy Blueprint HUD

## Status
Accepted

## Date
2026-12-13

## References
- `Source/Lamplighter/Public/UI/QuickSlotsWidget.h`
- `Source/Lamplighter/Private/UI/QuickSlotsWidget.cpp`
- `Source/Lamplighter/Public/UI/GameplayPlayerController.h`
- `Source/Lamplighter/Private/UI/GameplayPlayerController.cpp`
- `Source/Lamplighter/Private/QuickSlotsInventorySystem.cpp`
- `design/ui/ui-direction.md` §3.6 and D10
- `production/evidence/ui-01g-native-hud-2026-12-13.md`

## Context

The HUD was split between the native panels (inventory, crafting, furnace, container) and two
legacy Blueprints: `WB_HUD` (crosshair, block tooltip, selected name) and `WB_QuickSlots` (the
nine-slot hotbar), plus `UI_Horror` (a single persistent health/stamina bar). The UI direction
requires a 9 × 48 px hotbar, 2 px gaps, 24 px from the bottom edge, a 2 px sodium selection ring
with no glow, and **no health bar** (D10). The legacy hotbar used a stone frame, a separate count
overlay and a persistent amber bar.

`UQuickSlotsInventorySystem` is coupled to the Blueprint widget through reflection: it looks for
`ItemImages` / `ImageItemN`, `CountN`, `ItemName`, reads `SelectedID`, and calls a UFUNCTION named
`SelectedSlotID`. Any replacement must keep those names or every add/remove/placement path breaks.
The Blueprint also owns number-key selection and other input in its graph, which is not visible in
C++.

## Decision

1. **A native `UQuickSlotsWidget` owns the hotbar visuals.** It builds nine 48 px slots with 2 px
   gaps, a 1 px framed dark plaque, a 2 px sodium selection ring, 34 px icons, mono counts, a
   selected item name and the 4 s 1.000 → 1.008 breathing scale. It is hit-test invisible and
   never owns gameplay state; it reads `UQuickSlotsInventorySystem` every 0.15 s.
2. **Keep the reflection bridge.** The widget exposes `SelectedID` (`int32`), a `SelectedSlotID`
   UFUNCTION, an `ItemImages` array, widgets named `ImageItem1..9`, `Count1..9` and `ItemName`.
   `UQuickSlotsInventorySystem::ResolveQuickSlotsWidget` now prefers the controller's native HUD;
   the existing refresh/selection code works unchanged.
3. **Keep the Blueprint alive, hide its pixels.** `UQuickSlotsWidget` scans the viewport once per
   second and sets the legacy `WB_QuickSlots` render opacity to 0. The widget keeps ticking so any
   input/selection graph it owns still runs; the native HUD is authoritative for display and for
   `ResolveQuickSlotsWidget`.
4. **Native number keys.** The player controller binds `1`–`9` with `BindKey` and routes them
   through `UQuickSlotsInventorySystem::SetSelectedQuickSlotIndex`, so selection works even if the
   Blueprint never receives the key.
5. **Remove the persistent bar.** The native HUD collapses `UI_Horror`, which contains only the
   legacy health/stamina bar (SafeZone > Border > ProgressBar). This enforces D10: damage is
   communicated by the existing vignette, not a bar.
6. **No count overlay.** The controller no longer creates `UQuickSlotCountOverlay`; the native HUD
   draws counts for stacks above one. The selected name is hidden while any panel is open.

## Alternatives Considered

- **Delete `WB_QuickSlots` and its Blueprint graph.** Cleanest long term, but its input/selection
  graph is not visible in C++ and deleting it could silently break number keys, placement or
  Blueprint callers. Keeping it at opacity 0 is reversible and preserves behaviour.
- **Replace all of `WB_HUD` now (crosshair + block tooltip + subtitles).** The native HUD would
  have to reimplement the tooltip trace and the reticle before deleting the Blueprint; too much
  risk in one slice. The hotbar and the health bar are the visible violations of D10; the tooltip
  and reticle stay legacy until their own slice.
- **Keep the legacy bar and only restyle its colours.** Rejected: D10 removes the bar entirely;
  recolouring it would preserve the wrong grammar.
- **Drive the native HUD only through `RefreshQuickSlotVisual`.** Rejected: the initial HUD state
  and selected name would be empty until the next inventory mutation. The 0.15 s read model also
  covers saves, drag/drop and debug grants.

## Consequences

### Positive
- The hotbar now matches the UI direction and the native panel language; icons, counts, selection
  and the item name are one coherent surface.
- No health bar, per D10; the damage vignette remains the only damage feedback.
- The inventory/crafting/placement code is untouched: the reflection names preserve the API.
- Number-key selection works natively and through the legacy path.

### Negative
- The legacy `WB_QuickSlots` still ticks and is scanned once per second. Cost is negligible but it
  is technical debt until the Blueprint input graph is ported.
- The block tooltip and reticle are still the legacy `WB_HUD` versions; their restyle is the next
  UI-01 slice.
- The selected name is hidden while a panel is open rather than drawn above it; accepted to avoid
  overlapping the panel until the HUD gets a layout-aware name row.

## Validation Criteria
- `Lamplighter.UI.QuickSlotHudContract` checks the reflection names, the nine-slot count and the
  hit-test-invisible default.
- Standalone galleries show nine 48 px slots, 2 px gaps, a sodium ring on slot 3, counts and the
  selected name, with the legacy bar gone (`ui-01g-hud-items.png`, `ui-01g-hud-blocks.png`) and
  the name hidden under the inventory (`ui-01g-hud-inventory.png`).
- Suite **106/106** on 2026-12-13.

## Related Decisions
- ADR-0033 (inventory UI) — the native panel language this HUD matches.
- ADR-0045 (file-backed UI icons) — the icons the hotbar renders.
