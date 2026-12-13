# ADR-0050: Day/night mob ecology and player condition feedback

## Status
Accepted

## Date
2026-12-13

## References
- `Source/Lamplighter/Public/MobTypes.h` (`LamplighterMobRules`, Eye damage)
- `Source/Lamplighter/Private/MobCharacter.cpp` (`IsAggressionAllowed`, target gating)
- `Source/Lamplighter/Private/MobSpawnerSystem.cpp` (`BuildAllowedTypeWeights`)
- `Source/Lamplighter/Public/UI/CombatOverlayRules.h`
- `Source/Lamplighter/Private/UI/CombatFeedbackWidget.cpp`
- `Source/Lamplighter/Public/Audio/BreathSoundWave.h`
- `Source/Lamplighter/Private/PlayerVitalSystem.cpp`
- `Content/UI/Overlays/blood_overlay.png`
- `production/evidence/ui-01o-survivability-ecology-2026-12-13.md`

## Context

The v0.4 ecology spawned every hostile type at any hour, Rock Elementals and Spiders chased the
player in broad daylight, and the Eye Elemental's beam dealt 3 damage per tick on top of its
existing pressure. The player also had no readable health feedback beyond the rust damage flash
and the inventory panel, and the Blueprint sprint meter had no low-stamina audio.

Playtests needed clear day/night identity, a fairer Eye, readable survivability, and a reason to
listen for stamina.

## Decision

1. **One rule table.** `LamplighterMobRules` defines day-neutral types (Rock Elemental, Spider)
   and night-only spawns (Eye Elemental). The AI, spawner and tests consume the same functions.
2. **Day neutrality is behavioural.** `AMobCharacter::IsAggressionAllowed` gates target memory,
   retaliation and attacks; neutral mobs still wander, take damage and can be killed. Worlds
   without a day/night cycle retain the old aggressive behaviour.
3. **Eye Elemental: night-only and fairer.** The spawner filters the Eye out of its daytime
   weighted table. Its beam tick is halved from 3.0 to 1.5 and continues to use the shared typed
   damage path, which a regression test verifies does not change the player's movement mode or
   speed.
4. **HP is blood, not a bar.** A generated, white-keyed blood texture is composited over the
   screen by `UCombatFeedbackWidget`; opacity is a pure function of health percent (clean above
   70%, heavy near zero, full wash on death) with a small hit boost and critical pulse.
5. **Low stamina is audible.** `UPlayerVitalSystem` reads the existing Blueprint sprint meter
   (falling back to GAS stamina) and starts a synthesized procedural breath loop below 22%,
   with hysteresis to 30% and a fade on recovery/death.

## Consequences

- Daytime rock/spider encounters are safe unless the player chooses to mine them; night is the
  hostile window.
- Eye Elementals no longer appear in daytime spawn tables and deal half beam damage; the
  player can move while being hit.
- Health is legible without another HUD bar, matching the "no health bar" direction (D10).
- The breath bridge depends on Blueprint property names; the fallback keeps the feature alive if
  they change. The procedural loop can later be replaced by an authored sound without changing
  the rule.

## Alternatives considered

- **A health bar.** Rejected: design direction D10 keeps vitals out of the HUD; the blood screen
  uses the authored texture and the existing damage event.
- **A recorded breathing WAV asset.** Deferred: a runtime procedural wave avoids an import step
  and a 5 MB asset for a placeholder; an authored loop can replace it later.
- **Removing the Eye from the game during the day by destroying it.** Rejected: spawn filtering
  is cheaper and does not create pop-in/despawn churn.

## Validation

- `Automation RunTests Lamplighter`: 115/115 (new ecology, stats, spawn-weight, blood and
  breath tests; eye no-lock assertion in the GAS player test).
- Runtime audit: day/night aggression logs, spawn table 3→4 types, 23 natural night spawns in
  the 24–128 block band, 15% HP blood capture, 5% stamina breath on/off.
- Evidence: `production/evidence/ui-01o-survivability-ecology-2026-12-13.md`.
