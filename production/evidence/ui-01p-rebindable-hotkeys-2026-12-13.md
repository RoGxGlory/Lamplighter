# UI-01p — Rebindable, persistent gameplay input

Date: 2026-12-13
Status: Done
ADR: `Docs/architecture/adr-0051-persistent-rebindable-hotkeys.md`

## Problem

The advertised controls did nothing:

- Quick Slots 1–9, Inventory (`E`), Close Panel (`Tab`) and Drop Item (`A`) were bound to
  Enhanced Input actions that no mapping context contained, so their handlers never ran.
- Drop Item also failed for a second reason: `DropItemFromInventory` treats any in-viewport
  `WB_Inventory` widget as an open panel, then requires a hovered slot. The hidden legacy widget
  made the in-game key find no hovered slot and drop nothing.
- Jump (`Space`), Mine/Attack (LMB) and Place/Interact (RMB) worked but could not be changed.
- Movement (`Z`/`Q`/`S`/`D`) worked but could not be changed.
- Settings → CONTRÔLES was a placeholder with no rebinding and no persistence.

## Implementation

- `UInputBindingSubsystem` (`Source/Lamplighter/Public/Input/LamplighterInputBindings.h`)
  owns nineteen inputs: Move Forward/Back/Left/Right, Jump, Mine, Place, Quick Slot 1–9,
  Inventory, Close Panel, Drop Item.
  - Defaults: `Z` `S` `Q` `D`, `ESPACE`, `CLIC G.`, `CLIC D.`, `1`–`9`, `E`, `Tab`, `A`.
  - `SetKey` swaps a conflicting key to the previous key, refuses a swap that would give a raw
    hotkey a mouse button, persists `[Lamplighter.Input]` to `GameUserSettings.ini` and applies
    Enhanced actions immediately. `ResetToDefaults` re-seeds and persists.
  - `GetKeyLabel` renders `1`, `TAB`, `ESPACE`, `ÉCHAP`, `CLIC G.`, `CLIC D.`.
- **Raw hotkeys**: `AGameplayPlayerController::InputKey` reads the twelve C++-owned actions
  before `Super`, independent of Content input assets. They are keyboard-only.
- **Enhanced actions**: movement, Jump, Mine and Place keep their Blueprint or C++ handlers. The
  subsystem rewrites the matching mapping in `IMC_Default` in place (preserving gamepad mappings
  and authored triggers) and calls
  `UEnhancedInputLibrary::RequestRebuildControlMappingsUsingContext(IMC, true)`.
  - Jump → `IA_Jump`, Mine → `IA_Break`, Place → `IA_Interact` **and** `IA_PlaceBlock`
    (the C++ placement action, added at runtime). The old raw RMB `BindKey` is removed.
  - Movement → `IA_Move`. The four primary keyboard mappings are found by their modifiers
    (`SwizzleAxis` = forward/back, `Negate` = back/left); only the ZQSD/WASD primary is rewritten,
    leaving the arrow keys and the gamepad stick intact.
- `ApplyToMappingContext` runs when the gameplay controller adds `IMC_Default`, so saved keys are
  reapplied on every launch.
- Settings → CONTRÔLES: nineteen label + key-chip rows in three columns, capture prompt, ÉCHAP
  cancel, reset, persistence note, and a rejection message when a swap would break mouse input.
- Automated test `Lamplighter.Input.BindingDefaults` covers the nineteen defaults, raw/enhanced
  classification, movement classification, key validity and labels.

## Runtime evidence

### Root cause confirmed by the shipped context (`Saved/Logs/BlueprintGraphs2.log`)

`IMC_Default` maps movement, jump, mining, interact, baubles, pause and the wheel, but **no
`IA_Inventory`, `IA_DropItem`, `IA_QuickSlot*` or `IA_ClosePanel`**. The debug audit also shows
the character's Enhanced Input nodes:

```text
EIA IA_Break pin=Started   linked=Check Look At
EIA IA_Break pin=Ongoing   linked=Check Look At
EIA IA_Break pin=Completed linked=Reroute Node
EIA IA_Interact pin=Started linked=Is Valid
```

### Raw hotkeys (`Saved/Logs/InputTestComplete.log`)

```text
InputTest: key 5 -> slot 5.
InputTest: key 7 -> slot 7.
InputTest: E -> inventory open=1.
InputTest: E again -> inventory open=0.
InputTest: E then Tab -> inventory open=0.
Rebounded QuickSlot3 to Q.
InputTest: old key 3 -> slot 7 (must stay 7).
InputTest: new key Q -> slot 3 (must be 3).
InputTest: conflict swap -> slot 3=Four, slot 4=Q.
InputTest: key 4 after swap -> slot 3 (must be 3).
InputTest: slot 1 before drop = item 1001 x8, selected=1.
Drop hotkey: active slot 1, dropped=1.
InputTest: after A, slot 1 = item 1001 x7 (selected=1).
```

### Jump / Mine / Place (`Saved/Logs/EnhancedInputBreak.log`)

A real grounded pose and Enhanced Input dispatch were used after remapping
`Jump=J`, `Mine=K`, `Place=V`:

```text
EnhancedTest: IMC IA_Jump -> J.
EnhancedTest: IMC IA_Jump -> Gamepad_FaceButton_Bottom.
EnhancedTest: IMC IA_Break -> K.
EnhancedTest: IMC IA_Interact -> V.
EnhancedTest: IMC IA_PlaceBlock -> V.
EnhancedTest: after J falling=1 z=334.3 (new jump key must fire).
EnhancedTest: after old Space falling=0 z=0.0 (must stay grounded).
Place hotkey: placed block 15 at voxel 7,6,85.
EnhancedTest: crack stage 1 at 6,6,84.
EnhancedTest: crack stage 2 at 6,6,84.
...
EnhancedTest: crack stage 9 at 6,6,84.
EnhancedTest: defaults restored.
EnhancedTest: restored IMC IA_Jump -> SpaceBar.
EnhancedTest: restored IMC IA_Break -> LeftMouseButton.
EnhancedTest: restored IMC IA_Interact -> RightMouseButton.
EnhancedTest: restored IMC IA_PlaceBlock -> RightMouseButton.
```

- `J` jumps (velocity 334.3, falling), the old `Space` no longer jumps.
- `V` places a crafting table through the C++ placement action.
- `K` drives `IA_Break` and advances the crack from stage 1 to 9 on the targeted block
  (the hand break time is longer than the bench hold).
- The three Enhanced actions restore their defaults after `ResetToDefaults`.

### Movement (`Saved/Logs/MovementTest3.log`)

`MoveForward` was rebound to `W`; the pawn was put in flying mode so slope sliding could not
pollute the measurement:

```text
MovementTest: MoveForward rebound to W.
MovementTest: IA_Move key=W mods=InputModifierSwizzleAxis|.
MovementTest: IA_Move key=S mods=InputModifierSwizzleAxis|InputModifierNegate|.
MovementTest: IA_Move key=Q mods=InputModifierNegate|.
MovementTest: IA_Move key=D mods=none.
MovementTest: IA_Move key=Up mods=InputModifierSwizzleAxis|.
MovementTest: IA_Move key=Down mods=InputModifierSwizzleAxis|InputModifierNegate|.
MovementTest: IA_Move key=Right mods=none.
MovementTest: IA_Move key=Left mods=InputModifierNegate|.
MovementTest: IA_Move key=Gamepad_Left2D mods=InputModifierDeadZone|InputModifierScalar|.
MovementTest: start=X=600.000 Y=600.000 Z=8498.000 mode=flying.
MovementTest: after new W delta=X=65.968 Y=34.124 Z=0.000 |dX|=66.0 (must move).
MovementTest: old-key start=X=600.000 Y=600.000 Z=8498.000 mode=flying.
MovementTest: after old Z delta=X=0.000 Y=0.000 Z=0.000 |dX|=0.0 (must stay still).
MovementTest: defaults restored.
```

- The forward primary became `W`; back/left/right stayed `S`/`Q`/`D`.
- The four arrow mappings and the gamepad stick were untouched.
- `W` moved the pawn; the old `Z` produced zero displacement.
- `ResetToDefaults` restored the ZQSD forward mapping.

### Settings capture (`Saved/Logs/ControlsShot15.log`)

```text
ControlsShot: Slate key K -> Inventory is now K, ini='K'.
```

Screenshots:

- `Saved/Screenshots/WindowsEditor/settings-controls.png` — nineteen actions, three columns.
- `Saved/Screenshots/WindowsEditor/settings-controls-43.png` — the same page at 1024×768.
- `Saved/Screenshots/WindowsEditor/settings-controls-rebind.png` — `INVENTAIRE` waiting.
- `Saved/Screenshots/WindowsEditor/settings-controls-rebound.png` — `K` after capture.

### Persistence across restarts

Raw hotkeys (`Saved/Logs/PersistSet.log`, `PersistCheck.log`):

```text
PersistSet: Inventory=K written to GameUserSettings.ini.
PersistCheck: loaded Inventory=K (expected K).
PersistCheck: key K -> inventory open=1.
PersistCheck: defaults restored.
```

Jump (`Saved/Logs/EnhancedPersistSet.log`, `EnhancedPersistCheck.log`):

```text
EnhancedPersistSet: Jump=J written to GameUserSettings.ini.
EnhancedPersistCheck: loaded Jump=J (expected J).
EnhancedPersistCheck: IMC IA_Jump -> J.
EnhancedPersistCheck: defaults restored.
```

Movement (`Saved/Logs/MovePersistSet.log`, `MovePersistCheck.log`):

```text
MovePersistSet: MoveForward=W written to GameUserSettings.ini.
MovePersistCheck: loaded MoveForward=W (expected W).
MovePersistCheck: IA_Move key=W mods=InputModifierSwizzleAxis|.
...
MovePersistCheck: defaults restored.
```

`Saved/Config/WindowsEditor/GameUserSettings.ini` after the checks:

```ini
[Lamplighter.Input]
QuickSlot1=One
QuickSlot2=Two
QuickSlot3=Three
QuickSlot4=Four
QuickSlot5=Five
QuickSlot6=Six
QuickSlot7=Seven
QuickSlot8=Eight
QuickSlot9=Nine
Inventory=E
ClosePanel=Tab
DropItem=A
Jump=SpaceBar
Mine=LeftMouseButton
Place=RightMouseButton
MoveForward=Z
MoveBack=S
MoveLeft=Q
MoveRight=D
```

## Automated tests

`Lamplighter.Input.BindingDefaults` covers the action count, all nineteen defaults, raw/enhanced
classification, mouse-key validity and labels. Suite: **116/116 Success**.

## Packaged build

Rebuilt Windows x64 Shipping:

- `Saved/Builds/v0.4.0-alpha/Windows/Lamplighter.exe`
- `Saved/Builds/v0.4.0-alpha/Lamplighter-v0.4.0-alpha-Windows.zip`
- Installed **820,329,681 bytes** (80 files); zip **571,843,980 bytes**
- Zip SHA-256 `519DDCEF31DC967B187BEDAFE23DECAE5546175FF60F76E14AF0DB212B86BFDD`
- Shipping exe SHA-256 `FF7B07A15AC866FFF49EA85B545D763F1B469D06F1134B74B3B908A99D64231D`
- Main menu relaunched from the package.

## Limits

- Movement/jump/mine/place accept keyboard and mouse buttons; the twelve raw hotkeys are
  keyboard-only.
- The arrow-key movement alternates and gamepad mappings are preserved but not rebindable.
- Look is not rebindable yet; it would need Enhanced Input user settings.
