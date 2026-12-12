# ADR-0033: Inventory v1 reads the quick-slot facade; threat rim is a pure rule

## Status
Accepted

## Date
2026-12-12

## References
- `Source/Lamplighter/Public/UI/InventoryWidget.h`
- `Source/Lamplighter/Private/UI/InventoryWidget.cpp`
- `Source/Lamplighter/Public/UI/ThreatRules.h`
- `Source/Lamplighter/Private/Tests/ThreatRulesTests.cpp`
- `design/ui/ui-direction.md` §3.5–§3.6
- `production/evidence/ui-02-inventory-2026-12-12.md`
- ADR-0027 (POI), ADR-0032 (container loot)

## Context

`UInventoryWidget` was a 36-slot empty grid with no data. The game only has nine quick slots,
and ITEM-01/ITEM-02 (registry, authoritative inventories, crafting UI) are not implemented. The
UI direction also forbids pausing the world for the inventory: the Angel must remain a threat
while the player looks at their kit.

`UQuickSlotsInventorySystem` is a static facade over a global nine-slot array, not an actor
component or subsystem with change delegates. `UPlayerVitalSystem` already exposes delegates and
public read-only values. A full view-model layer would require a new inventory authority and
change notifications that ITEM-02 is meant to introduce.

## Decision

1. **The inventory shows the real model.** Nine slots, not thirty-six. Icons come from
   `AChunkActor::GetBlockIconTexture`; counts, key numbers and the selected name are separate
   text blocks.
2. **It reads, never owns.** `RefreshFromInventory` copies `GetAllQuickSlots()` and reads the
   owning pawn's `UPlayerVitalSystem`. No item, vitals or selection state is stored on the
   widget.
3. **Refresh cadence is 0.25 s while visible.** The panel refreshes on open and on a slow timer;
   the world is not paused and no per-frame binding is added.
4. **Threat is a pure rule.** `IsThreatInRange` (< 15 blocks) and `ComputeThreatPulse` (0.8 Hz)
   live in `UI/ThreatRules.h`; the widget finds the nearest alive `WeepingAngel` and maps the
   pulse to a 0.08–0.20 alpha on a 6 px rim. No icon, arrow, number or text.
5. **The health-bar HUD is not added.** `ui-direction.md` explicitly removes hearts and bars;
   the damage vignette (UI-01a) is the health presentation. The inventory shows a text summary
   only.
6. **View models are deferred to ITEM-02.** The direct read is intentionally a v1 bridge; when
   ITEM-02 creates an authoritative inventory, it should publish a view model and the widget
   should bind to it.

## Alternatives Considered

- **Keep the 36-slot grid and fill the first nine.** Rejected: it lies about the model and
  invites drag/drop expectations that do not exist.
- **Build the view-model layer now.** Rejected: it would require a new inventory authority and
  change delegates before ITEM-01/ITEM-02 define stacks and containers.
- **Pause the world while the inventory is open.** Rejected: `ui-direction.md` §3.5 makes the
  real-time inventory a core horror rule; pausing would be an escape from the Angel.
- **Add a health/stamina bar to the HUD.** Rejected: §3.6 removes bars/hearts; the damage
  vignette is the health read.
- **Put the threat logic in the widget only.** Rejected: the pulse/range rules are pure and
  testable in `ThreatRules.h`.

## Consequences

### Positive

- The inventory is truthful and usable now: real slots, icons, counts, selected name, vitals.
- The threat rim makes the real-time inventory legible without a new UI asset.
- The pure threat rules are covered by automation.

### Negative / limits

- No drag/drop, split, take/leave, crafting tab or item descriptions until ITEM-01/ITEM-02.
- The 0.25 s facade poll is a bridge, not the final data flow; ITEM-02 should replace it.
- Threat detection is distance-only; audio/desaturation and line of sight remain future polish.
- The Blueprint HUD's top-left placeholder bar is outside this widget; HUD restyle remains.

## Performance Implications

Nine text/image updates and one Angel scan at 4 Hz while the panel is open. The panel is hidden
otherwise. No per-frame allocation and no new persistent actors.

## Migration Plan

- ITEM-02 introduces the authoritative inventory and view model; `RefreshFromInventory` becomes
  a bind to the view model.
- The threat rule can move to a HUD subsystem if the tell is also needed outside the inventory.
- A crafting tab can be added to the panel without changing the slot model.

## Validation Criteria

- `Lamplighter.UI.ThreatRules`: range boundary 15 blocks, negative distance, normalized pulse,
  pulse changes over time.
- PIE: nine slots show real icons/counts, selected slot/name, vitals text, and no fake 36-grid.
- PIE: a frozen Angel at 12 blocks sets `IsThreatActive` and a 0.08–0.20 alpha; beyond 15 blocks
  the rim is transparent.
- Full suite green at **77/77** (2026-12-12).

## Related Decisions

- `ui-direction.md` §3.5/§3.6 owns the real-time inventory, no-health-bar and threat-tell rules.
- ADR-0032 owns the container loot data the inventory receives.
- UI-01a owns the damage vignette/death screen; UI-02/ITEM-02 own the final inventory authority.
