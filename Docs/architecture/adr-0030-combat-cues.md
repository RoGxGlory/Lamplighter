# ADR-0030: Combat cues are a data-driven, asset-free presentation layer

## Status
Accepted

## Date
2026-12-12

## References
- `Source/Lamplighter/Public/Combat/CombatCueRules.h`
- `Source/Lamplighter/Private/Combat/CombatCueRules.cpp`
- `Source/Lamplighter/Public/Combat/CombatCueSubsystem.h`
- `Source/Lamplighter/Public/Combat/HitCueActor.h`
- `Source/Lamplighter/Public/Combat/CombatCameraShake.h`
- `Source/Lamplighter/Public/PlayerVitalSystem.h`
- `Source/Lamplighter/Private/UI/CombatFeedbackWidget.cpp`
- `Source/Lamplighter/Private/UI/GameplayPlayerController.cpp`
- ADR-0028 (typed damage), ADR-0029 (death pipeline)
- `production/evidence/combat-06-cues-2026-12-12.md`

## Context

COMBAT-06 requires hit cues, camera feedback, VFX and SFX. The project has no hit sound assets,
`Content/GameplayCues/` is empty, and there is no one-shot impact Niagara system. Waiting for
authored assets would leave every hit, explosion, fall and poison tick silent and visually flat,
and would block combat readability in the M1 slice.

The damage side already carries `EDamageType`. What is missing is one presentation rule table and
one execution path that both the player and future systems can use without each caller branching
on damage type or needing a content asset.

## Decision

1. **`LamplighterCombat::MakeCueSpec` is the single cue rule table.** It maps `EDamageType`
   (plus a lethal modifier) to colour, camera-shake scale, light radius/intensity, impact scale
   and procedural sound volume/pitch. All callers use the same values.
2. **`UCombatCueSubsystem` is world-scoped and cosmetic.** It spawns a short-lived
   `AHitCueActor` (point light + emissive core) and a synthesised 0.16 s impact thump. It never
   changes health, damage, death or loot state and no-ops on dedicated servers.
3. **Camera shake is a native `ULegacyCameraShake` subclass.** The local player controller starts
   it on `OnPlayerDamaged` and multiplies the cue scale by the user's camera-shake setting.
4. **The HUD owns its own presentation.** `UCombatFeedbackWidget` binds `OnPlayerDamaged` for
   the type-coloured vignette and `OnPlayerMeleeHit` for the hit marker. Gameplay never calls a
   widget; the UI never owns damage state.
5. **Gameplay publishes events, not visuals.** `UPlayerVitalSystem` broadcasts
   `OnPlayerDamaged`/`OnPlayerMeleeHit` and asks the cue subsystem for world feedback. Other
   systems can subscribe without depending on the implementation.
6. **No asset dependency in v1.** The impact actor uses engine basic shapes and the sound is
   generated at runtime. Authored Niagara/sound assets can replace the internals later without
   changing the rules or call sites.

## Alternatives Considered

- **Wait for authored VFX/SFX.** Rejected: combat would remain unreadable and COMBAT-06 would
  block on content work that is not scheduled.
- **Reuse existing looping Niagara systems (`NS_Fire`, `NS_Teleport`).** Rejected: most are
  looping or context-specific; an impact needs a short, self-terminating one-shot. Spawning a
  looping system per hit would leak visual noise and cost.
- **Blueprint cue actors and Blueprint camera shakes.** Rejected: adds graph duplication and
  asset dependencies for a small, deterministic presentation rule.
- **Screen-only feedback (vignette + hit marker).** Rejected: melee/projectile hits need a
  spatial world cue so the player can read where the hit landed.
- **A per-damage-type actor class.** Rejected: one actor with a data-driven spec is simpler and
  avoids class sprawl.

## Consequences

### Positive

- Combat is readable now, without any content assets.
- One rule table tunes all damage categories; lethal hits scale consistently.
- Camera shake respects the accessibility setting.
- Replacing the placeholder VFX/SFX later is an internal change, not an API change.

### Negative / limits

- The v1 look is a light/core burst, and the thump is synthetic; final art/audio is still needed.
- Cues are local/cosmetic and not replicated; multiplayer presentation needs a client cue path.
- A short-lived actor and audio wave are allocated per hit; hits are rare, so this is acceptable
  for M1 but should be pooled if combat density rises.
- The hit marker is currently a rotated `+`; the final crosshair treatment is UI polish.

## Performance Implications

Each hit spawns one actor with a point light and one sphere for 0.2 s, plus one 0.16 s procedural
wave. No per-frame work beyond the existing widget tick. At the M1 hit rate this is negligible;
pooling is the mitigation if a future horde fight makes it measurable.

## Migration Plan

- `AUDIO-01` and the art pass replace the procedural wave and basic-shape core through
  `FCombatCueSpec`/`AHitCueActor` internals.
- Multiplayer adds a client-side cue RPC/subscription; the rules table and delegates stay.
- No save schema change.

## Validation Criteria

- `Lamplighter.Combat.CueRules`: category colours/shake ordering, lethal amplification, valid
  ranges.
- `Lamplighter.Combat.ImpactCueSpawnsActor`: one world actor and one counted cue per call.
- `Lamplighter.Combat.HitMarkerEvent`: `OnPlayerMeleeHit` activates the marker and unbinding
  clears it.
- PIE: Fire `4` produces shake `0.45` and cue/sound counters `+1`; Poison `3` produces `0.25`
  and `+1`; both tints are visible in captures.
- Full suite green at **73/73** (2026-12-12).

## Related Decisions

- ADR-0028 defines the damage categories the cue table keys on.
- ADR-0029 provides the death event; a future death cue can subscribe to it.
- UI-01a/UI-03 own the HUD and accessibility presentation.
