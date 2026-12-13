# ADR-0051: Persistent rebindable gameplay input (raw and Enhanced)

## Status
Accepted

## Date
2026-12-13

## References
- `Source/Lamplighter/Public/Input/LamplighterInputBindings.h`
- `Source/Lamplighter/Private/Input/LamplighterInputBindings.cpp`
- `Source/Lamplighter/Private/UI/GameplayPlayerController.cpp` (`InputKey`, `TryExecuteBoundAction`, placement)
- `Source/Lamplighter/Private/UI/SettingsWidget.cpp` (`BuildControlsPage`)
- `Source/Lamplighter/Private/UI/InventoryWidget.cpp` (`NativeOnKeyDown`)
- `Source/Lamplighter/Private/Tests/InputBindingsTests.cpp`
- `production/evidence/ui-01p-rebindable-hotkeys-2026-12-13.md`

## Context

The v0.4 build advertised Quick Slots 1–9, Inventory (`E`), Close Panel (`Tab`), Drop Item (`A`),
Jump (`Space`), Mine/Attack (LMB) and Place/Interact (RMB), but the first four did nothing:

- They were bound to Enhanced Input actions that no mapping context contained (`IA_Inventory`,
  `IA_DropItem`, …), so the handlers behind them were dead code.
- Drop Item also failed because `DropItemFromInventory` treats any in-viewport `WB_Inventory`
  widget as an open panel and then requires a hovered slot. The hidden legacy widget made the
  in-game key find no hovered slot.
- Settings → Contrôles was a placeholder.

Jump, mine and place did work because their actions (`IA_Jump`, `IA_Break`, `IA_Interact`) are
mapped in `IMC_Default` and consumed by the character Blueprint. They still needed to become
rebindable and persistent, without breaking their existing Blueprint/C++ handlers.

## Decision

1. **One subsystem owns nineteen inputs.** `UInputBindingSubsystem` (GameInstance subsystem) stores
   Move Forward/Back/Left/Right, Jump, Mine, Place, Quick Slot 1–9, Inventory, Close Panel and
   Drop Item.
2. **Two execution paths, one UI.**
   - **Raw hotkeys** (the twelve slots/inventory/utility actions) are read by
     `AGameplayPlayerController::InputKey` before `Super`, so they work regardless of Enhanced
     Input assets. They are keyboard-only, preventing a mouse binding from making mining or
     placing unplayable.
   - **Enhanced actions** (movement, Jump, Mine, Place) keep their authored Blueprint or C++
     handlers. A rebind rewrites the matching mapping in `IMC_Default` in place (preserving
     triggers, modifiers and the gamepad mapping) and calls
     `UEnhancedInputLibrary::RequestRebuildControlMappingsUsingContext(Context, true)`.
3. **Movement rewrites IA_Move by direction.** The four keyboard movement mappings are identified
   by their authored modifiers (swizzle = forward/back, negate = back/left) and only the primary
   ZQSD/WASD mapping is rewritten. The arrow-key alternates and the gamepad stick keep their
   authored keys.
4. **Place maps two actions.** `IA_Interact` drives the Blueprint interaction and
   `IA_PlaceBlock` drives the C++ placement pipeline. The latter is absent from the authored
   context and is added at runtime; the old raw right-mouse `BindKey` is removed.
5. **Conflicts swap across both paths.** A key already owned by another action is exchanged with
   the previous key. A swap that would give a raw hotkey a mouse button is refused (the settings
   page keeps listening and explains why).
6. **Persistence is immediate.** Every change is written to `[Lamplighter.Input]` in
   `GameUserSettings.ini` and reapplied to `IMC_Default` when the gameplay controller adds its
   mapping contexts, so it survives a restart.
7. **Settings owns the rebinding UI.** The Contrôles page builds nineteen label + key-chip rows
   in three columns, captures the next key or (for movement/Jump/Mine/Place) mouse button,
   cancels on ÉCHAP, offers RÉINITIALISER LES TOUCHES, and shows a rejection message instead of
   silently failing.

## Consequences

- All advertised gameplay inputs work in Shipping and survive a restart.
- Jump/mine/place still run through their original Blueprint or C++ code; the subsystem only
  changes which physical key actuates the action.
- The IMC asset is mutated in memory at runtime. That is deliberate: it avoids editing binary
  Content assets and is reapplied from config every session.
- Raw hotkeys are keyboard-only; Enhanced actions accept mouse buttons. Movement and look remain
  on their authored mappings — rebinding look would need Enhanced Input user settings and is out
  of scope for this request. Movement's arrow-key alternates are preserved and not rebindable.
- The gamepad mappings are preserved because only the first non-gamepad mapping is rewritten.

## Alternatives considered

- **Fix the Enhanced Input assets only.** Rejected: the mappings are binary Content, the failure
  recurs whenever a context is missing, and user remapping still needs infrastructure.
- **Route jump/mine/place through the raw-key path.** Rejected: mining is held/triggered and
  placement is shared with Blueprint interaction; reimplementing them in the controller would
  duplicate gameplay logic and break the Blueprint boundaries.
- **Enhanced Input User Settings (`UEnhancedInputUserSettings`).** The long-term path for every
  action (including movement/gamepad), but it requires player-mappable key settings on each
  mapping. Runtime IMC rewriting achieves the requested result without binary asset surgery. It
  can replace this layer later for movement.
- **Bind every key with `InputComponent::BindKey`.** Rejected: BindKey captures the key at setup
  time, so runtime rebinds would require rebuilding the input component and could double-fire
  alongside Enhanced Input.
