# ADR-0034 — Render presets and temporal upscaling (TSR)

- **Status:** Accepted (2026-12-12)
- **Amended by:** `adr-0035-dlss-fsr-upscalers.md` — DLSS/FSR are now installed as optional
  upscalers; TSR remains the default.
- **Deciders:** user, technical director, art director
- **Related:** `adr-0020` (simulation), `SEC-…` none; UI-02a settings screen; PERF-04 runtime benchmark

## Context

Lamplighter keeps the authored UE 5.8 look: Lumen global illumination, Lumen reflections, dynamic
shadows, TSR at native resolution. In the editor-free benchmark at 1600×900 the game runs at ~7.5 ms/frame (134 FPS) with the
**render thread/GPU** as the limiter (RT 7.45 ms, GPU 6.85 ms) and the game thread at 4.3 ms
(`production/evidence/standalone-runtime-benchmark-2026-12-12.md`).

Measurements show the remaining strict-native wins are small: disabling all shadows saves
~0.84 ms and 159 draw calls, and the Lumen look accounts for the rest of the GPU budget. Cutting
Lumen/shadows further changes the art direction the project committed to. The user asked for a
quality preset that preserves the current look and a performance preset with a real FPS gain,
selectable and persisted from the in-game settings screen.

NVIDIA DLSS is **not installed** in the engine on this machine: only `Reflex` and
`GeForceNOWWrapper` exist under `Engine/Plugins/Runtime/Nvidia`. Shipping a DLSS option without the
plugin would fail or fall back silently.

## Decision

1. Two first-class presets, stored in `[Lamplighter.GameSettings]` as
   `GraphicsPreset` + `ResolutionScale`:
   - **Quality** — `ResolutionScale=100`, TSR at native resolution. The authored look; default.
   - **Performance** — `ResolutionScale=67`, TSR reconstructs to the output resolution.
   - **Custom** — the player moves the internal-resolution slider (50–100 %); the preset switches
     to Custom automatically.
2. The renderer mapping is explicit: `r.AntiAliasingMethod=4` (TSR) and
   `r.ScreenPercentage=<ResolutionScale>`, applied with `ECVF_SetByGameSetting` on load and on
   every change, so the menu wins over scalability defaults but a player console value still can
   override it.
3. The settings screen (Graphics tab) exposes a "Profil graphique" dropdown, an internal-resolution
   slider and a note that TSR is the active upscaler. DLSS is **reserved** in the data
   (`Upscaler`) and documented in the UI note, and will be added only when the NVIDIA plugin is
   installed; no fake option is shown.
4. The chosen values persist through `UGameSettingsSubsystem` (the single writer of the ini) and
   apply at GameInstance initialisation, so the menu and the game start with the saved preset.
5. Defaults remain **Quality**: existing players and the art direction keep the current look until
   they opt into Performance.
6. **First-run default is resolution-aware**: 1440p and above start on Performance (67 %), below
   1440p on Quality (100 %). An already-saved preset is never overridden.

## Consequences

- Performance at 1600×900 in the deterministic standalone bench: frame p50 7.46 → **6.27 ms**
  (−16 %), GPU 6.85 → **5.58 ms**, 134 → **159 FPS** with identical materials, lighting and
  post-process chain. At 1440p: 11.33 → **7.98 ms** (−30 %), 88 → **125 FPS**; the 50 % slider
  reaches 7.05 ms (~142 FPS). At 1440p the pixel saving is larger in absolute terms.
- The Performance preset trades internal resolution for reconstruction; TSR ghosting/sharpness
  must be checked on foliage, torches and the voxel grid at 16:9, 21:9 and 4:3. Quality remains
  the default below 1440p and the visual reference.
- Native 1440p pass budget: Lumen GI+reflections 1.09 ms, shadows 0.67 ms, volumetrics 0.71 ms;
  the rest is base pass + TSR + post + submission. No sub-millisecond native knob justifies a
  visible feature loss, so the product lever is the resolution preset, not Lumen/shadow cuts.
- `r.ScreenPercentage` below 100 requires TSR (SM5/DX11 minimum); the presets do not change the
  engine feature level.
- The setting is a renderer state, not gameplay state: it is not replicated and does not affect
  saves.
- When DLSS is added, `Upscaler=1` becomes valid and the dropdown gains an entry; the TSR path
  stays as the portable fallback.

## Alternatives considered

- **Strict native only**: no meaningful GPU gain; rejected.
- **Reduce Lumen/shadows by default**: visible art-direction regression; rejected.
- **DLSS-only**: plugin absent, cannot ship; rejected.
- **Plain resolution scaling without a temporal upscaler**: visibly worse at 67 %; rejected.
- **Per-frame dynamic resolution**: unpredictable image quality in a voxel scene; out of scope.

## Evidence

- `production/evidence/standalone-runtime-benchmark-2026-12-12.md` (Quality baseline and shadow A/B).
- `production/evidence/render-presets-2026-12-12.md` (preset measurement, UI screenshots).
- Automation: `Lamplighter.Settings.PresetScaleMapping` (85/85 suite).
