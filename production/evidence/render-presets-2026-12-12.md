# Render presets and TSR (2026-12-12)

**Verdict:** PASS. Quality keeps the authored native-resolution look; Performance (TSR at 67 %)
cuts the frame time by **24 %** with the same materials, lighting and post-process chain. Both are
selectable and persisted from the in-game settings screen.

## Implementation

- `FGameSettings` gains `GraphicsPreset` (`ELamplighterGraphicsPreset`), `ResolutionScale`
  (50–100) and a reserved `Upscaler` field. They persist in `[Lamplighter.GameSettings]`.
- `UGameSettingsSubsystem::ApplyGraphicsSettings()` sets `r.AntiAliasingMethod=4` (TSR) and
  `r.ScreenPercentage=<scale>` with `ECVF_SetByGameSetting`, on load and on every change.
- Defaults: **Quality = 100 %**, **Performance = 67 %**, **Custom** when the player moves the
  slider off a preset value.
- Graphics tab: "Profil graphique" dropdown + "Résolution interne (%)" slider + upscaler note.
- DLSS is **not installed** in this engine build (only Reflex/GeForceNOWWrapper). The option is
  reserved in data and the UI states that TSR is active; no fake DLSS entry is shown.

## Measurement

Deterministic standalone bench: 1600×900, `-VoxelBenchGod -VoxelBenchPose -VoxelBenchNoMobs`,
5 s warmup after load, 600 frames, 197 chunks. Two Quality runs bracket the Performance run.

| Preset | Frame p50 | Frame p95 | GT p50 | RT p50 | GPU p50 |
|---|---:|---:|---:|---:|---:|
| Quality (100 %) run 1 | 8.56 | 9.72 | 4.84 | 8.56 | 7.70 |
| Quality (100 %) run 2 | 8.53 | 9.84 | 4.62 | 8.52 | 7.82 |
| **Performance (67 %)** | **6.50** | **7.65** | **3.74** | **6.50** | **5.94** |

- **−2.05 ms p50 (−24 %)**; ~118 → **~154 FPS** at 1600×900.
- GPU −1.8 ms (−24 %). Draws/primitives stay in the same volume (634 draws, 4.52 M primitives
  vs 609–621 / 4.3–4.4 M); the gain is fill-rate, not culling.
- Run-to-run GPU clock warm-up moves an identical scene by up to ~1.4 ms, so the pair matters
  more than any single run.

## UI verification

- `production/evidence/render-preset-quality.png` — Graphics tab with the preset dropdown at
  "Qualité — natif (100 %)", internal-resolution slider at 100, TSR note.
- `production/evidence/render-preset-performance.png` — after selecting Performance through the
  dropdown: the field reads "Performance — TSR (67 %)", the slider moves, and the live
  `r.ScreenPercentage` reads **67**. Selecting Quality again restores **100**.
- The preset is applied to the running renderer immediately (CVar check in PIE), and persisted
  through `UGameSettingsSubsystem::Save()`.

## Tests

`Automation RunTests Lamplighter`: **85/85**, including the new
`Lamplighter.Settings.PresetScaleMapping` (Quality↔100, Performance↔67, everything else Custom).

## Caveats

- TSR at 67 % must be visually checked on foliage, torches and the voxel grid at 16:9, 21:9 and
  4:3 before release; Quality remains the default for visual sign-off.
- DLSS requires the NVIDIA plugin; when installed, `Upscaler` can enable it and TSR stays the
  portable fallback.
