# UI-01n - Themed combo-box popup (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **110/110**.

Evidence: `ui-01n-settings-dropdown.png`.

## Why

UI-01k themed the closed combo field, but the open dropdown still used the default Slate
table-row style. The last screenshot review left it as the only known default-styled surface.

## Change

- `UI/UiKit` adds `MakeTableRowStyle`: dark even/odd rows, sodium hover/focus, bone text.
- `USettingsWidget::MakeDropdown` applies it with `SetItemStyle`, plus the themed combo
  scrollbar through `ScrollBarStyle` (applied at construction; deprecation pragmas keep the
  build clean).
- `AGameplayPlayerController::DebugSettingsPanel` now sets `FInputModeUIOnly` and shows the
  cursor so the bench can open a dropdown; it still does not pause the world.

## Validation

- `ui-01n-settings-dropdown.png`: the TSR dropdown opens over the settings panel with a dark
  list, bone labels, a sodium selected row, dark scrollbar and no white Slate sheet. Captured
  from a real Win32 window with a synthetic click.
- Build Succeeded; 110/110.

## Caveats

- The popup is a transient state; the list height is still capped by `MaxListHeight` (450) and
  scrolls with the themed bar.
- The settings page behind remains interactive only in this bench path; the real `Esc` flow
  uses the same widgets and input mode.
