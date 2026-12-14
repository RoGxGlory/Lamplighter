# ADR-0052: Procedural audio, subtitles and applied accessibility

## Status
Accepted

## Date
2026-12-14

## References
- `Source/Lamplighter/Public/Audio/ProceduralSfx.h`
- `Source/Lamplighter/Public/Audio/GameplayAudioSubsystem.h`
- `Source/Lamplighter/Public/UI/SubtitleSubsystem.h`
- `Source/Lamplighter/Public/UI/SubtitleWidget.h`
- `Source/Lamplighter/Private/UI/ReticleWidget.cpp`
- `Source/Lamplighter/Private/UI/GameSettingsSubsystem.cpp`
- `Source/Lamplighter/Public/UI/LamplighterUIStyle.h`
- `Source/Lamplighter/Private/Tests/AudioFeedbackTests.cpp`
- `production/evidence/audio-01-feedback-accessibility-2026-12-14.md`

## Context

The v0.4 build had combat impacts and breath, but the rest of the world was silent: block breaks
and placements, footsteps, pickups and mobs had no audio. The settings screen persisted subtitle
size, UI text scale and a colourblind mode, but nothing applied them. The crosshair was always
visible, even when aiming at the sky or with a panel open.

## Decision

1. **Audio is synthesised, not imported.** `LamplighterAudio::GetSfxSpec` is a value-only cue table;
   `UGameplayAudioSubsystem` turns the spec into a `USoundWaveProcedural`. Material, footstep and
   ambience selection are pure functions with automation coverage. Authored WAVs can replace the
   DSP later without changing call sites or cue names.
2. **World events own the hooks.** The audio subsystem binds `OnBlockMiningCompleted` and
   `OnBlockPlaced`; pickups, mob attacks/deaths and Angel breaches call it at their existing
   transition points. The gameplay path never depends on audio to function.
3. **One subtitle channel.** `USubtitleSubsystem` publishes `FLamplighterSubtitleCue`; a single
   native widget renders it. Only meaningful cues are published, with a 0.5 s duplicate guard.
4. **Accessibility applies live.** `ApplyAccessibilitySettings` sets Slate's application scale on
   load and on change. `CriticalIndicatorColor` remaps damage/cue colours for the three
   colour-vision profiles, preserving alpha. Subtitles read the toggle and size at display time.
5. **The crosshair uses the shared camera target.** The dot fades after 3 s without an
   interactable, using `AChunkActor::GetGlobalTargetedBlockVoxel` rather than the legacy cached
   target. A panel open forces the dot target to zero.

## Consequences

- The Shipping build has audible feedback and ambience with no audio assets to import or cook.
- Subtitles and UI scale work for deaf and low-vision players; colourblind profiles change the
  critical damage cues.
- The procedural palette is a placeholder: it is intentionally simple and authored assets can
  replace it later.
- The UI scale is a global Slate scale, not a per-widget text scale. On 1024×768 at 130 % some
  screens may need scrolling; this is documented.
- The light/fuel arc is deferred until a handheld fuel-consuming light exists; torches are
  infinite today.

## Alternatives considered

- **Import WAV assets now.** Rejected for v0.5: no audio authoring pipeline or assets exist, and
  the procedural layer validates the hooks, mix and subtitle flow first. Authored recordings can
  replace the palette without changing the architecture.
- **Per-widget font scaling for UI text scale.** Rejected: it requires tracking base font sizes
  across every native widget and reapplying on rebuild. Slate's application scale is live and
  covers all UMG in one place.
- **Simulate colourblindness with a full matrix.** Rejected: the goal is distinguishable critical
  indicators, not a faithful simulation. The palette remap keeps alpha and luminance and is
  testable.
- **Keep the legacy cached block target for the crosshair.** Rejected: it flickered while the
  camera swept the sky and prevented the fade. The shared camera-ray helper is authoritative.
