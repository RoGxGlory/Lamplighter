# UI-01a — Combat damage vignette and death screen (2026-12-12)

**Verdict:** PASS for the damage flash, the low-health pulse, the death panel and the
vitals binding.
**Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, EngineWire MCP, full editor-window captures.

## Test

1. Started PIE on a fresh save; the player pawn had 20 HP.
2. Called `UPlayerVitalSystem::ApplyDamage(15)`.
3. Waited one frame and captured the game window.
4. Called `UPlayerVitalSystem::Kill()`.
5. Waited 1.2 s (Slate applies the new visibility on the next frame) and captured again.

## Observed

| Check | Result |
|---|---|
| Health after `ApplyDamage(15)` | 5 / 20 |
| Damage vignette | Full-screen rust tint; opacity `clamp(15/6, 0.18, 0.72) = 0.72`, decaying over 1.2 s |
| Low-health pulse | Active at 5 HP (`<= 25%`), 0.07–0.12 opacity |
| Kill result | `bIsAlive = false`, `OnPlayerDied` fired |
| Death panel | Full-screen 88% void border, `SIGNAL LOST` / `YOU DIED` / `Respawning...` centered |
| Widget in viewport | `CombatFeedbackWidget_0`, Z-order 10000, text set confirmed by `widget_list` |
| UI-owned gameplay state | None; the widget only reads vitals and subscribes to delegates |

The first death capture was taken before Slate rendered the new frame and still showed the
low-health tint; the 1.2 s capture shows the final panel.

## Implementation

- `UCombatFeedbackWidget` is a native `UUserWidget`; the tree is built in C++ (border flash,
  death border, vertical text column). No widget Blueprint is required.
- `AGameplayPlayerController` creates it in `BeginPlay` and calls `AddToViewport(10000)`.
  A 0.5 s retry timer and a `NativeTick` self-heal bind `UPlayerVitalSystem` whichever of
  possession or widget creation happens first.
- `OnHealthChanged` drives the flash: `DamageFlash = clamp(Damage / 6, 0.18, 0.72)`.
  At or below 25% health the overlay pulses at 0.07–0.12 and is suppressed while dead.
- `OnPlayerDied` shows the panel; `OnHealthChanged` with a positive value hides it again.
- The full-screen slot comes from `AddToViewport` itself. Do **not** call
  `SetPositionInViewport` or `SetDesiredSizeInViewport` afterwards: in UE 5.8 each call
  replaces the managed slot with an auto-sized one and collapses the overlay into the
  top-left corner.

## Images

![Damage vignette](ui-01-damage-vignette.png)

![Death screen](ui-01-death-screen.png)

## Limitations

- The death screen is player-only; the cross-actor death pipeline is still `COMBAT-05`.
- No hit VFX/SFX or camera feedback yet (`COMBAT-06`).
- HUD restyle and accessibility remain `UI-01`/`UI-03`.
- Full automation suite after this slice: **68/68**.
