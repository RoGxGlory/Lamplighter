# ADR-0048: Retire the legacy Blueprint HUD and move placement to C++

## Status
Accepted

## Date
2026-12-13

## References
- `Source/Lamplighter/Public/UI/GameplayPlayerController.h`
- `Source/Lamplighter/Private/UI/GameplayPlayerController.cpp`
- `Source/Lamplighter/Private/Debug/LegacyHudPort.cpp`
- `Source/Lamplighter/Private/Debug/BlueprintAudit.cpp`
- `Source/Lamplighter/Lamplighter.Build.cs`
- `Content/General_Blueprints/Minecraft_Systems/AC_Inventory.uasset`
- `Content/General_Blueprints/Minecraft_Systems/AC_DestroySystem.uasset`
- `Content/General_Blueprints/Minecraft_Systems/AC_BlockPlacement.uasset`
- `Content/Variant_Horror/Blueprints/BP_HorrorCharacter.uasset`
- `Content/Interfaces/BPI_Inventory.uasset`
- `production/evidence/ui-01i-legacy-hud-retired-2026-12-13.md`

## Context

UI-01g/UI-01h replaced the visible HUD with native widgets, but the legacy Blueprints still
existed and were wired into gameplay:

- `AC_DestroySystem` created `WB_HUD` and added it to the viewport; `WB_HUD` contained
  `WB_QuickSlots`, the reticle and the block tooltip.
- `AC_Inventory` found the HUD with `GetAllWidgetsOfClass` and stored it as `HUD`.
- `AC_BlockPlacement` cached `HUD -> WB_QuickSlots` and read the selected slot from it.
- `BP_HorrorCharacter` handled `IA_SwitchItem` (mouse wheel, `Axis1D`) by calling
  `WB_QuickSlots::SwitchSlot`, and called `HideAndClearImageSlot` after placement.
- `BPI_Inventory::GetHUDRef` returned `WB_HUD_C*`; `BP_HorrorCharacter` implemented it.
- `AC_DestroySystem` also cached `WB_BlockInfo` (a HUD child) for block info.

The native HUD could not be the only HUD while those references existed; deleting the assets
without surgery would leave null widgets and "Accessed None" on scroll/placement. `IA_PlaceBlock`
was not mapped in any Input Mapping Context, so the Blueprint placement graph had no normal input
trigger; the C++ `HandlePlacePressed` path (already used by the place-table bench) was disabled by
`bCppOwnsPlacement = false`.

## Decision

1. **Port the wheel natively.** `AGameplayPlayerController` binds the existing `IA_SwitchItem`
   (`Axis1D`) with `ETriggerEvent::Triggered`, applies an 80 ms cooldown and clamps the selected
   index in `[0, 8]`. Number keys 1–9 stay native.
2. **Move placement to the C++ pipeline.** `bCppOwnsPlacement` defaults to true and the right
   mouse button is bound to `HandlePlacePressed` (no IMC maps `IA_PlaceBlock`). The C++ path
   traces, resolves the selected quick slot through `ResolveQuickSlotsWidget` (native), calls
   `TryPlaceBlock` and consumes the item. The old Blueprint placement graph is retired.
3. **Remove every HUD reference with a two-pass editor command.**
   `mdw.Debug.PortLegacyHud dry|apply|delete`:
   - pass 1 collects and removes every node that is a legacy HUD variable, a HUD-creating
     widget/tool, a call consuming a HUD variable (`SetVisibility` on `WB_BlockInfo`, `SwitchSlot`,
     `HideInfo`, `GetAllWidgetsOfClass`, `HideAndClearImageSlot`, `IA_SwitchItem`) or a
     `GetHUDRef` event;
   - pass 2 removes the `HUD`, `WB_QuickSlots`, `WB_BlockInfo` and `CachedQuickSlots` variables,
     the `GetHUDRef` function graph and the `BPI_Inventory` interface from its implementer;
   - pass 3 recompiles/saves every Blueprint again so no generated class keeps a stale interface
     signature; a compile error aborts the deletion.
4. **Delete only after the registry is clean.** The command ignores the `WB_HUD -> WB_QuickSlots`
   child edge, requires zero external referencers, then deletes both assets with
   `ObjectTools::DeleteAssets`. `delete` is a separate mode so a new process can re-check a stale
   registry.
5. **Keep the audit tools.** `mdw.Debug.DumpBlueprintGraphs` and `mdw.Debug.PortLegacyHud` remain
   editor-only developer tools; everything is compiled out in non-editor targets.

## Alternatives Considered

- **Keep the legacy widgets at opacity 0 as a hidden placement adapter.** Rejected: it retains
  the assets and a duplicated tick/trace, and leaves the HUD ownership split; the mirror approach
  was a temporary bridge, not a port.
- **Delete the assets without graph surgery.** Rejected: `AC_DestroySystem` would create a null
  widget, `AC_Inventory`/`AC_BlockPlacement` would store nulls, and scroll/placement would log
  Accessed None or silently use slot 0.
- **Restyle the Blueprint tooltip/hotbar.** Rejected: the native HUD already owns the visuals and
  the widget names are generic; editing the Blueprint would preserve the technical debt.
- **Keep the Blueprint placement and only change its HUD reads.** Rejected as a larger graph
  rewrite for a path that had no mapped input; the C++ pipeline is already tested by the
  place-table bench and consumes items through `TryPlaceBlock`.

## Consequences

### Positive
- The visible and logical HUD is entirely native; both legacy widget assets are deleted.
- Right mouse button placement works through the C++ pipeline; the place-table bench still opens
  ÉTABLI and consumes the item.
- The 15-minute/gallery/placement runs show no missing-asset or Accessed None errors.
- The surgery is reproducible and auditable with the editor commands.

### Negative
- The Blueprint `AC_BlockPlacement` component still exists (HUD-free) and its `PlaceBlock` event
  has no remaining HUD cache; it should be removed in a later component cleanup.
- `BPI_Inventory` remains as an empty interface asset; it can be deleted once no other consumer
  is found.
- The C++ placement path does not reproduce every Blueprint attach-meta nuance; standard block
  placement and crafted table placement are validated, rotating/fence-style meta needs a follow-up
  if the content starts using it.
- The Blueprint assets are now LFS-tracked after saving; the old binary blobs are migration debt
  already present in the repository.

## Validation Criteria
- `mdw.Debug.PortLegacyHud apply` reports 38 matched nodes/variables, zero compile errors, and
  `WB_HUD` referencers 0 / `WB_QuickSlots` only the `WB_HUD` child.
- `mdw.Debug.PortLegacyHud delete` reports `delete result: 2`.
- Standalone gallery shows the native hotbar/tooltip with no legacy bar or panel
  (`ui-01i-hud-native.png`), and the place-table bench places at (3,2,78), interacts and opens
  ÉTABLI (`ui-01i-place-table-panel.png`).
- Automation **109/109**; purge removes the two test tables.
