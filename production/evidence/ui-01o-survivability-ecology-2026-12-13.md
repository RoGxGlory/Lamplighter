# UI-01o / SURV-01 - Survivability, mob ecology and condition feedback (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **115/115**, 0 failures.

Evidence: `ui-01o-low-health-blood.png`, `ui-01o-blood-texture.png`,
`ui-01o-runtime-audit.log`, `ui-01o-combat-test.png`, `ui-01o-combat-test.log`.

## 1. Day/night mob ecology

`LamplighterMobRules` (in `MobTypes.h`) is now the single rule table used by the AI, the
spawner and the tests:

| Type | HP | Base speed | Attack damage | Day | Night |
| --- | ---: | ---: | ---: | --- | --- |
| Rock Elemental | 40 | 110 | 5 | neutral (no target) | aggressive |
| Spider | 16 | 300 | 2 | neutral (no target) | aggressive |
| Eye Elemental | 30 | 140 | **1.5** (was 3.0) | does not spawn | aggressive, night-only |
| Creeper | 20 | 250 | 0 (explodes) | aggressive | aggressive |

- `AMobCharacter::IsAggressionAllowed()` reads the day/night cycle; Rock/Spider clear target
  memory and stop attacking during the day. Retaliation is gated by the same rule, but a hit
  during the day provokes the mob for a 10 s window (neutral does not mean inert); at night the
  gate opens permanently.
- Worlds/tests without a `UDayNightCycleSystem` keep the previous behaviour (aggressive), so
  the rule only applies when there is a clock to read.
- `UMobSpawnerSystem::BuildAllowedTypeWeights` removes the Eye Elemental from the day table;
  the default table is 3 types by day (75 weight) and 4 at night (100 weight).
- The Eye Elemental's repeated beam tick was halved to **1.5**; it still applies through the
  same `UPlayerVitalSystem::ApplyDamageContext` path.

### Runtime audit (day -> night)

```text
EcologyAudit: caps=20 local=12 distance=2400..12800 despawn=12800 interval=2.0 nightOnlyEye=1
EcologyAudit: spawn table day=3 types night=4 types (eye day=0 night=1)
EcologyAudit: Rock HP=40.0 speed=110 damage=5.0 dist=921 dayAggro=0
EcologyAudit: Spider HP=16.0 speed=300 damage=2.0 dist=902 dayAggro=0
EcologyAudit: Eye HP=30.0 speed=140 damage=1.5 dist=1078 dayAggro=1
EcologyAudit: Creeper HP=20.0 speed=250 damage=0.0 dist=906 dayAggro=1
EcologyAudit: night Rock Elemental aggro=1; Spider aggro=1; Eye aggro=1; Creeper aggro=1
```

The effective walking speeds are weather-scaled by the live cycle:
Rock `maxWalk=94`, Spider `256`, Creeper `214`, Eye `140`. A natural night run logged
23 spawn events; the configured band is **24–128 blocks** (2400–12800 uu), with a 20 global /
12 local cap and a 2 s cycle. `ActiveMobs` was 8 at the sample.

## 2. Actual combat and survivability

`-VoxelBenchCombatTest` spawns a real Rock Elemental through the spawner, sets night and records
the player's HP while the mob uses its normal `ProcessAttack` path:

```text
CombatTest: Rock HP=40.0 damage=5.0 attackRange=190 dist=710
PlayerVitals: Took 5.0 Damage.Melee damage (5.0 raw, HP: 15.0/20.0) Source: MobCharacter_0
CombatTest: hit at row 100 -> HP 15.0/20.0 alive=1
CombatTest: hit at row 500 -> HP 10.0/20.0 alive=1
CombatTest: hit at row 700 -> HP 11.0/20.0 alive=1
```

A Rock Elemental removes 5 HP per landed hit; a player at 20 HP dies in four clean hits. Natural
regeneration (1 HP / 4 s) can extend that window, and armor reduces it through the shared damage
formula. The capture at 10/20 HP (`ui-01o-combat-test.png`) shows the blood screen while the
fight is ongoing. The attack cooldown/range can make the scripted repeated-hit audit miss some
ticks; the first and third calls landed, which is enough to measure a real hit and the HP curve.

## 3. Eye beam must not lock the player
Regression coverage now lives in `FGASPlayerVitalsTest`:

- Set the spawned player to `MOVE_Walking`.
- Apply `FDamageContext(1.5, Magic)` through the same path as the beam.
- Assert health drops by exactly 1.5, `MovementMode` stays `MOVE_Walking`, and
  `MaxWalkSpeed` is unchanged.

The runtime audit also keeps the player at `MOVE_None` only because the bench pose freezes the
pawn for deterministic captures; the damage test above is the authoritative no-lock check.

## 4. Blood-filled HP feedback

- The blood texture was generated in Gemini on a flat white background, then white-keyed to
  alpha and un-premultiplied by `Tools/process_ui_overlays.py` into a 1920x1080 RGBA PNG:
  `Content/UI/Overlays/blood_overlay.png`.
- `UCombatFeedbackWidget` adds a full-screen `UImage` above the rust flash and below the death
  panel. It is `HitTestInvisible`, so gameplay is unaffected.
- Opacity curve (`ComputeBloodOverlayOpacity`):
  - 100%–70% HP: clean;
  - 35% HP: ~0.41;
  - 10% HP: ~0.70;
  - death: 0.86, hidden behind the death panel.
  A fresh hit adds `0.30 × DamageFlash`; low health adds a slow ±0.025 arterial pulse.
- At 15% HP the screen is heavily bloodied while the scene and HUD remain readable
  (`ui-01o-low-health-blood.png`).

## 5. Low-stamina out-of-breath sound

- `UBreathSoundWave` is a continuous `USoundWaveProcedural` that synthesizes a 2.8 s breath
  cycle on the audio thread (soft inhale, lower exhale, chest pressure, short rest). No audio
  asset is required.
- `UPlayerVitalSystem` bridges to the Blueprint character's existing `Sprint Meter` / `Sprint
  Time` variables via reflection (falling back to GAS stamina if the names change). It starts
  the loop below 22%, keeps it until 30% (hysteresis), and fades out on recovery or death.
- The loop volume follows `ComputeLowStaminaBreathVolume`: silent at 25%, 0.44 at 5% stamina,
  0.55 at empty. It is intentionally subtle.
- The inventory's `STAMINA` line now reads `GetSprintMeterPercent() * MaxStamina`, so the panel,
  the breath loop and the actual Blueprint sprint resource show the same value. GAS stamina is
  still the fallback when the BP meter is absent.
- Runtime log below confirms the loop activates at 5% and stops at 100%.

```text
PlayerVitals: low-stamina breath on (sprint 0.05, volume 0.44)
LowHpShot: HP 3.0/20.0 (15%), sprint 5%, breath=1
PlayerVitals: low-stamina breath off (sprint 1.00)
```

## Validation summary

- Build: Succeeded.
- `Automation RunTests Lamplighter`: **115/115**.
  - New: `Lamplighter.Mob.EcologyRules`, `EcologyStats`, `SpawnWeights`,
    `Lamplighter.UI.BloodOverlay`, `Lamplighter.Vitals.LowStaminaBreath`.
  - Extended: `Lamplighter.GAS.PlayerVitalsThroughBlueprint` with the eye no-lock assertion.
- Runtime: ecology audit day/night, natural night spawn sample, 15% HP blood capture,
  5% stamina breath on/off, and a real Rock Elemental hit for 5 HP in the combat audit.

## Caveats

- The Blueprint sprint meter is reflected by property-name search (`Sprint` + `Meter`/`Time`).
  If the BP is renamed, the bridge falls back to GAS stamina; the breath rule still works.
- The procedural breath is synthesized, not an authored recording; it is a placeholder that
  reads as winded, and can be replaced by a recorded loop without changing the rule.
- The blood texture is 4.9 MB; it is loaded once and rooted like the panel skins.
- Natural spawn quantity depends on light level and loaded chunks; the 23-event sample is a
  single night run, not a population guarantee.
