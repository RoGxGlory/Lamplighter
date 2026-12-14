# AUDIO-01 / UI-01i / UI-03 — feedback, subtitles and accessibility

Date: 2026-12-14
Status: Done
Release: v0.5.0-alpha
ADR: `Docs/architecture/adr-0052-feedback-and-accessibility-layer.md`

## Scope

- Procedural gameplay audio with no imported assets.
- Native subtitles for important cues.
- Crosshair fade after 3 s without an interactable.
- Live UI/text scale and colourblind-safe critical indicators.
- Runtime verification and a Windows Shipping package.

## Implementation

### Audio

`UGameplayAudioSubsystem` (`Source/Lamplighter/Public/Audio/GameplayAudioSubsystem.h`) is a
ticking world subsystem. It synthesises `USoundWaveProcedural` cues from the value-only recipes in
`Audio/ProceduralSfx.h`:

- block break: stone, wood, soft ground and glass;
- block placement: stone, wood and soft thud;
- footsteps: material under the player, speed-derived cadence, alternating foot variants;
- pickup, mob groan/attack/death, Angel stone-grind, player hurt, UI click;
- ambience beds: day forest, night wind, underground drips.

The subsystem binds `AWorldGenerator::OnBlockMiningCompleted` and `OnBlockPlaced`; placement
broadcasts the delegate from `PlayPlacementFeedback`, pickup calls from
`ABlockItemPickup::TryAddToPlayerInventory`, mobs call from `ProcessAttack`/`HandleDeath`, and the
Angel calls from `TryBreach`.

### Subtitles

`USubtitleSubsystem` publishes `FLamplighterSubtitleCue`; `USubtitleWidget` renders the current cue
at the bottom centre. Only meaningful cues are published (mob presence/death, Angel breach,
pickup) to avoid spam. The widget reads `bSubtitles` and `SubtitleSize` from
`UGameSettingsSubsystem` on every cue and while displaying.

### Crosshair

`UReticleWidget` stores the dot root and fades its render opacity over 120 ms when no interactable
has been seen for 3 s. The target comes from `AChunkActor::GetGlobalTargetedBlockVoxel` (the same
camera-ray helper as the block tooltip), so looking at the sky clears the target. A panel open
forces the dot target to 0.

### Accessibility

- `UGameSettingsSubsystem::ApplyAccessibilitySettings` calls
  `FSlateApplication::SetApplicationScale(Settings.UITextScale)` on load and whenever the scale
  changes.
- `LamplighterUI::CriticalIndicatorColor` remaps red/green/blue critical cues for deuteranopia,
  protanopia and tritanopia while preserving alpha. It is applied to the damage vignette, the
  world impact flash and the combat cue actor colour.
- `UGameSettingsSubsystem::Load` now applies accessibility after loading.

## Runtime evidence

### Feedback bench (`Saved/Logs/FeedbackTest17.log`)

The bench snapped the pawn to a flat 20-block run, set the UI scale, played audio cues, showed a
subtitle and then looked at the sky:

```text
FeedbackTest: flat walk pose at X=-2350.000 Y=3450.000 Z=7800.000.
FeedbackTest: app scale=1.30 (target 1.30).
FeedbackTest: sfx=4 ambient=0.
FeedbackTest: pawn speed=250.0 ground=1 falling=0 mode=1 pos=X=-2068.862 Y=3450.000 Z=7798.000.
FeedbackTest: looking at the sky for crosshair fade.
FeedbackTest: crosshair target=0 opacity=0.00 no-target=3.16.
FeedbackTest: final sfx=8 footsteps=3 ambient=1 ticks=1267.
FeedbackTest: app scale restored to 1.00.
```

- UI scale applied at 1.30 and restored.
- Audio cues counted (mob vocal, ambience, break, UI, footsteps).
- Ambience bed fired after its scheduled 9 s.
- Crosshair target lost, opacity reached 0.00 after 3.16 s.

### Screenshots

- `Saved/Screenshots/WindowsEditor/feedback-subtitles.png` — `ANGE / Un raclement de pierre
  derrière vous.` at 130 % UI scale.
- `Saved/Screenshots/WindowsEditor/crosshair-target.png` — dot visible while a Grass block is
  targeted.
- `Saved/Screenshots/WindowsEditor/crosshair-faded.png` — dot gone after 3.16 s of sky.

### Tests

- `Lamplighter.Audio.ProceduralRules`: cue durations/frequencies/volumes, material mapping,
  footstep cadence bounds, ambience selection, variant pitch range.
- `Lamplighter.UI.CriticalIndicatorColour`: off preserves the colour; deuteranopia/protanopia/
  tritanopia change it; alpha is preserved; green is remapped.
- Full suite: **118/118 Success**.

### 15-minute standalone soak (`Saved/Logs/Soak-v050.log`)

1600×900, flat forest run, no mobs, 900 s recording:

```text
Voxel benchmark: 135690 frames in 900.1 s | avg 6.63 ms | p50 6.22 | p95 9.20 | p99 10.38 |
max 45.87 | over 16.7 ms: 32 (0.0%), over 33.3 ms: 4 (0.0%)
engine times: GT p50 2.85 p95 3.99 | RT p50 6.21 p95 9.17 | GPU p50 5.06 p95 8.19
```

The audio, subtitle and crosshair systems did not introduce a measurable frame-time regression;
the p95/p99 are the best recorded for the project so far.

## Packaged build

- `Saved/Builds/v0.5.0-alpha/Windows/Lamplighter.exe`
- `Saved/Builds/v0.5.0-alpha/Lamplighter-v0.5.0-alpha-Windows.zip`
- Installed **820,369,169 bytes** (80 files); zip **571,860,620 bytes**
- Zip SHA-256 `D8B4467BF21B9C54AC1C71BAA03D5C29B976429251ADEF921D6DF99631697675`
- Shipping exe SHA-256 `CF9206DBE120EB98E84CE743F562E54F2AC67D2F6A735E38E11EF9923318DEDF`
- Symbols zip **73,828,694 bytes**
- Main menu relaunched from the package and shows `v0.5.0-alpha · build 20261214`.

## Limits

- Look is not rebindable; movement arrows and gamepad buttons are preserved but not exposed.
- The light/fuel arc is deferred because torches are infinite and no handheld fuel value exists.
- Audio is procedural placeholder design; authored recordings can replace it without changing the
  cue rules.
- UI text scale is global Slate scale; 130 % on 1024×768 may need scrolling on some screens.
