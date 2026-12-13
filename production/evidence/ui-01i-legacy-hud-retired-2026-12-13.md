# UI-01i — Legacy Blueprint HUD retired (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **109/109**.
Evidence: `ui-01i-hud-native.png`, `ui-01i-hud-inventory.png`,
`ui-01i-place-table-panel.png`.

## What was removed

The native HUD (UI-01g/h) already drew the hotbar, reticle, tooltip and damage feedback, but the
legacy Blueprints were still wired into the game. The editor audit found:

| Blueprint | Legacy nodes/variables |
| --- | --- |
| `AC_Inventory` | `GetAllWidgetsOfClass`, `Set HUD`, `HUD` variable |
| `AC_DestroySystem` | `CreateWidget WB_HUD`, `Set HUD`, 2× `Get HUD`, 2× `Get WB_BlockInfo`, `HideInfo`, `HUD` variable |
| `AC_BlockPlacement` | 3× `Get HUD`, 3× `Get WB_QuickSlots`, `Set/Get CachedQuickSlots`, `CachedQuickSlots` variable |
| `BP_HorrorCharacter` | `IA_SwitchItem`, 2× `Get HUD`, 2× `Get WB_QuickSlots`, `SwitchSlot`, `HideAndClearImageSlot`, `BPI_Inventory` implementation |
| `BPI_Inventory` | `GetHUDRef` function (return type `WB_HUD_C*`) |

`AC_DestroySystem` was the only creator of `WB_HUD`; `WB_HUD` contained `WB_QuickSlots` as a
child. `AC_BlockPlacement` read the selected slot from that widget, and `BP_HorrorCharacter`
mapped `IA_SwitchItem` (`Axis1D`) to its `SwitchSlot`. `IA_PlaceBlock` was not mapped in any IMC,
so the Blueprint placement graph had no normal input trigger.

## Port

- **Wheel**: `AGameplayPlayerController` binds `IA_SwitchItem` (`ETriggerEvent::Triggered`) with an
  80 ms cooldown and clamps the selected slot; number keys 1–9 stay native.
- **Placement**: `bCppOwnsPlacement` defaults to true and the right mouse button is bound to
  `HandlePlacePressed`. The C++ path traces, resolves the native quick slot, calls
  `TryPlaceBlock` (which consumes the item) and keeps the native ÉTABLI interaction.
- **Surgery**: `mdw.Debug.PortLegacyHud dry|apply|delete` (editor-only, in
  `LegacyHudPort.cpp`). Dry-run + apply remove the nodes/variables in three passes, remove
  `GetHUDRef` and the `BPI_Inventory` interface from its implementer, then recompile/save every
  Blueprint. A compile error aborts the deletion.
- **Deletion**: after a new process reported `WB_HUD` referencers 0 and `WB_QuickSlots` only
  referenced by `WB_HUD`, `delete` ignored that child edge and removed both assets
  (`delete result: 2`).

## Validation

- **Gallery** (`ui-01i-hud-native.png`): native hotbar, counts, sodium ring, selected name and
  compact tooltip; no amber health bar and no legacy tooltip/hotbar. The game log has no
  `WB_HUD`/`WB_QuickSlots`, `Accessed None`, or Blueprint compile errors.
- **Inventory** (`ui-01i-hud-inventory.png`): native inventory over the native hotbar, name/tooltip
  hidden, no legacy widgets.
- **Placement** (`ui-01i-place-table-panel.png`): `-VoxelBenchPlaceTable -VoxelBenchGod
  -VoxelBenchClearInventory -VoxelBenchPose=200,200,7898,0,-30 -VoxelBenchFrames=460`; the C++
  path placed at (3,2,78), `InteractWithTargetBlock` returned 1, ÉTABLI opened with the native
  recipe book and hotbar.
- **Cleanup**: `-VoxelBenchPurgeTables -VoxelBenchClearInventory` removed the 2 tables placed by
  the test runs; the inventory is empty.
- **Automation**: **109/109**.

## Caveats

- `AC_BlockPlacement` is still a component on the character; its graph no longer has HUD
  references and its `PlaceBlock` event is dormant. Remove the component in a later cleanup.
- `BPI_Inventory` is now an empty interface asset; it can be deleted once no consumer remains.
- The C++ placement path uses attach meta 0; standard blocks and the crafting table are validated.
  Rotating/fence-style meta is a follow-up if content needs it.
- The physical mouse wheel/RMB gestures were not injected; the native wheel handler and the C++
  placement path were driven through the same functions by the bench. Run the manual route once
  with a real mouse to confirm the feel.
