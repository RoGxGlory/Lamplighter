# UI-02a — Live inventory + Angel threat rim (2026-12-12)

**Verdict:** PASS for the nine live quick slots, icons/counts, selected slot, vitals summary
and the 0.8 Hz threat rim.
**Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, EngineWire MCP.

## Test

1. Started PIE and added the power kit (Generator 1, Electric Lamp 2, Coal 4) to the quick
   slots.
2. Pressed Tab; listed the live UMG and captured the panel.
3. Spawned a `BP_WeepingAngel` 12 blocks from the player, froze its tick and unpossessed it so
   it could not kill the player during the capture.
4. Read `IsThreatActive()` / `GetThreatAlpha()` and captured the panel again.
5. Ran `Lamplighter.UI.ThreatRules`.

## Observed

| Check | Result |
|---|---|
| Panel | `FIELD KIT` / `INVENTAIRE`, 3×3 grid, sodium rail |
| Slots | Generator 1 (selected), Electric Lamp 2, Coal 4, six empty slots |
| Empty slots | Icon hidden, count empty, key number still visible |
| Selected | `Generator`, sodium ring on slot 1 |
| State | `HP 20 / 20`, `STAMINA 100 / 100`, `ARMOR 0`, `LEVEL 0 · XP 0 / 7` |
| Refresh | panel re-reads quick slots/vitals every 0.25 s while open; world stays live |
| Threat at 12 blocks | `IsThreatActive() = true`, `GetThreatAlpha() = 0.112` (pulse between 0.08 and 0.20) |
| Threat beyond 15 blocks | false, rim alpha 0 |

## Implementation

- `UInventoryWidget` is a native C++ panel created by `AGameplayPlayerController` (Tab).
- It reads `UQuickSlotsInventorySystem::GetAllQuickSlots()` and `UPlayerVitalSystem` directly;
  it owns no items or vitals. The old 36-slot placeholder grid is replaced by the nine slots the
  game actually has.
- Slot icons come from `AChunkActor::GetBlockIconTexture`; counts and key numbers are separate
  text blocks. The selected slot is resolved through the live `WB_QuickSlots` widget.
- `LamplighterUI::IsThreatInRange` / `ComputeThreatPulse` are pure rules; the widget finds the
  nearest alive `WeepingAngel`, maps it to the 6 px rim and pulses at 0.8 Hz.
- The world is not paused (design: pausing would be an escape from the Angel).

## Images

![Inventory panel](ui-02-inventory.png)

![Inventory threat rim](ui-02-threat-rim.png)

## Limitations

- No drag/drop, split, take/leave or crafting tab yet: those wait for ITEM-01/ITEM-02 and the
  crafting grid.
- The inventory reads the static quick-slot facade on a 0.25 s timer instead of a view model;
  ITEM-02 should introduce the view-model/delegate path.
- Threat detection is distance-only (no line of sight, audio cue or desaturation).
- The existing Blueprint HUD still shows its top-left placeholder bar; HUD restyle remains.
- Full suite after this slice: **77/77**.
