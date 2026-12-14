# Audio & Subtitles

Status: Implemented v1 (procedural)
Owner: audio-director / narrative-director
Sources: `Source/Lamplighter/Public/Audio/ProceduralSfx.h`,
`Source/Lamplighter/Public/Audio/GameplayAudioSubsystem.h`,
`Source/Lamplighter/Public/UI/SubtitleSubsystem.h`, ADR-0052

## 1. Overview

Every gameplay sound is synthesised at runtime from a small value-only cue table. There are no
imported WAV assets in the v0.5 build. The same cue names and call sites are ready for authored
recordings later. Important sounds also publish a subtitle cue, so the game remains readable with
the audio muted or with a hearing impairment.

## 2. Player Fantasy

The world should feel physical and watched: stone cracks under a pick, footsteps change with the
ground, something heavy breathes in the dark, and the Angel's breach is heard before it is seen.
Subtitles turn those sounds into a second, quieter channel of information: a speaker label and one
short line at the bottom of the screen, never a wall of text.

## 3. Detailed Rules

### 3.1 Cue families

| Family | Cues | Source rule |
|---|---|---|
| Block break | stone, wood, soft, glass | `BreakCueForBlock(BlockID)` |
| Block place | stone, wood, soft | `PlaceCueForBlock(BlockID)` |
| Footstep | stone, wood, soft | `FootstepCueForBlock(BlockID)`, local player only |
| Pickup | two-tone blip | pickup success |
| Mob | groan, attack, death | `ProcessAttack` / `HandleDeath` |
| Angel | stone grind | `UWeepingAngelComponent::TryBreach` on a broken block |
| Player | hurt layer | `AGameplayPlayerController::HandlePlayerDamaged` |
| UI | click | explicit UI call |
| Ambience | day, night, underground | `AmbienceFor(TimeOfDay, bUnderground, Variant)` |

### 3.2 World hooks

- `AWorldGenerator::OnBlockMiningCompleted` → break cue at the voxel centre.
- `AWorldGenerator::OnBlockPlaced` (broadcast by `PlayPlacementFeedback`) → place cue.
- `ABlockItemPickup::TryAddToPlayerInventory` on a successful add → pickup cue + subtitle.
- `AMobCharacter::ProcessAttack` (after the cooldown gate) → attack cue.
- `AMobCharacter::HandleDeath` (after the alive→dead transition) → death cue + subtitle.
- `UWeepingAngelComponent::TryBreach` after `BreakBlockAtVoxel` succeeds → Angel grind + subtitle.
- The audio subsystem is cosmetic: a missing audio device disables playback but never gameplay.

### 3.3 Footsteps

- Local player, `IsMovingOnGround()`, horizontal speed > 5 cm/s.
- Material from the voxel under the capsule; fallback 80 cm lower.
- Step interval from speed; alternating left/right variants.
- No footsteps while swimming, flying, or in a menu.

### 3.4 Ambience

- A timer fires 9 s after world begin play, then every 14–26 s.
- Underground wins over time of day: player voxel Z < surface height − 2.
- Day = 06:00–18:00; night otherwise.
- Each bed is 5–6 s long, low volume, and never loops; the next timer creates the bed.

### 3.5 Subtitles

- One cue at a time, bottom centre, 168 px above the bottom edge.
- Speaker label: mono 11 px × `SubtitleSize`, sodium.
- Line: UI 16 px × `SubtitleSize`, bone, wrapped, max 900 px wide.
- Duration 1–10 s; identical lines within 0.5 s are ignored.
- Subtitles are shown only if `bSubtitles` is true; the toggle is read live.
- Published cues: mob presence/death, Angel breach, pickups. Attack grunts are not subtitled.

## 4. Formulas

- `FootstepInterval = clamp(0.55 − Speed / 2500, 0.26, 0.55)` seconds.
  - Walk 250 cm/s → 0.44 s; sprint 500 cm/s → 0.33 s; stationary → 0.55 s.
- `VariantPitch = 1 + (frac(sin(Variant × 12.9898) × 43758.5453) × 2 − 1) × PitchVariation`.
  - PitchVariation is 0.12 for footsteps, 0.05 for impacts, 0 for ambience.
- `AmbienceFor(Time, Underground, Variant)`:
  - `Underground → AmbienceUnderground`
  - `Time < 0.25 or Time > 0.75 → AmbienceNight`
  - else `AmbienceDay`.
- Short cue envelope: `exp(−t × 5 / Duration) × min(1, t / 0.004)`.
- Ambience envelope: `sin(π × t / Duration)`.
- Subtitle display: `Hold = clamp(Duration, 1, 10)`, fade in 0.12 s, fade out 0.25 s.

## 5. Edge Cases

- **Dedicated server / headless**: audio subsystem returns before spawning waves; subtitles still
  have no local widget and are inert.
- **No audio device**: `PlaySfx` returns; gameplay and subtitles are unaffected.
- **Panel open**: subtitles remain visible; the crosshair hides. Subtitles do not block clicks.
- **Subtitles off mid-cue**: the widget hides on the next tick and on the next cue.
- **Subtitle size changed mid-cue**: applied on the next cue; the current line keeps its font until
  it ends.
- **Repeated identical cue within 0.5 s**: suppressed by `USubtitleSubsystem`.
- **Footstep on air/water**: block id 0 falls back to stone; water uses the soft cue.
- **Angel breach without a broken block**: no cue.
- **Mob attack while daytime-neutral**: `ProcessAttack` returns before the cue.

## 6. Dependencies

- `AWorldGenerator` (mining/placement delegates, block scale, height queries).
- `AMobCharacter`, `UWeepingAngelComponent` (attack/death/breach transitions).
- `ABlockItemPickup` (successful pickup).
- `UGameSettingsSubsystem` (`bSubtitles`, `SubtitleSize`, `UITextScale`, `ColourblindMode`).
- `AGameplayPlayerController` (subtitle widget creation, player hurt hook, crosshair target).
- `UCombatCueSubsystem` (existing impact sound/flash; colourblind remap applied there).
- ADR-0052; ADR-0030 (combat cues); ADR-0051 (input/UI ownership).

## 7. Tuning Knobs

| Knob | Default | Range | Effect |
|---|---:|---:|---|
| `FootstepInterval` base | 0.55 s | 0.26–0.55 | step cadence |
| Footstep speed divisor | 2500 | 1500–4000 | how fast sprint shortens steps |
| Ambience first delay | 9 s | 4–15 | time before the first bed |
| Ambience interval | 14–26 s | 8–40 | bed frequency |
| Subtitle duration | cue-specified | 1–10 s | reading time |
| Subtitle size | 1.0 | 0.85–1.30 | font scale |
| Cue volume | per spec | 0–1 | mix balance |
| Variant pitch | 0.05–0.12 | 0–0.2 | repetition variation |
| UI text scale | 1.0 | 0.85–1.30 | global Slate scale |

## 8. Acceptance Criteria

1. A stone, wood, soft and glass block each play a distinct break cue; the same block types play a
   place cue.
2. Walking on stone, wood and soft ground plays the matching footstep family at a speed-derived
   cadence; no footsteps while stationary.
3. A pickup plays a blip and publishes a subtitle; a mob groan/death publishes a subtitle; an Angel
   breach publishes a grind.
4. Ambience switches between day, night and underground using the clock and the surface height.
5. Subtitles can be disabled and resized in settings without a restart; at most one cue is visible.
6. The crosshair fades to 0 after 3 s without an interactable and while a panel is open.
7. UI text scale changes apply live (85–130 %) and survive a restart.
8. Colourblind modes change the damage/cue colours while preserving alpha.
9. No audio or subtitle path changes health, damage, inventory or world state.
10. Automation suite remains green (118/118 at v0.5).
