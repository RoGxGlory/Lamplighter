# Render presets and upscalers (2026-12-12)

**Verdict:** PASS. Quality keeps the authored native-resolution look; Performance (67 %) cuts the
frame time by **16 % at 1600×900** and **30 % at 1440p**. TSR, DLSS and FSR are all selectable and
persisted from the settings screen. The first measurement pass ran with **Path of Exile 2 in the
background**; its numbers are invalid and were replaced by the clean pass below.

## Implementation

- `FGameSettings` gains `GraphicsPreset` (`ELamplighterGraphicsPreset`), `ResolutionScale` (50–100)
  and `Upscaler` (0 TSR, 1 DLSS, 2 FSR, 3 TAA native). They persist in
  `[Lamplighter.GameSettings]`.
- `UGameSettingsSubsystem::ApplyGraphicsSettings()` sets `r.AntiAliasingMethod=4`,
  `r.TemporalAA.Upsampling=1`, then the selected technique:
  - TSR: `r.ScreenPercentage=<scale>`;
  - DLSS: `r.NGX.DLSS.Enable=1` + screen percentage;
  - FSR: `r.FidelityFX.FSR.Enabled=1` + `QualityMode` derived from the scale.
- Defaults: **Quality = 100 %**, **Performance = 67 %**, **Custom** when the slider moves off a
  preset value. TSR is the default technique. On a first run at **1440p or above**, the default is
  Performance; below 1440p it is Quality. An existing saved choice is preserved.
- Graphics tab: upscaler dropdown (TSR always; DLSS/FSR when available), "Profil graphique"
  dropdown, internal-resolution slider and a note that follows the selection.

## Measurement (clean pass: PoE2 closed, `nvidia-smi` checked)

Deterministic standalone bench: `-VoxelBenchGod -VoxelBenchPose -VoxelBenchNoMobs`, 5 s warmup,
197 chunks, RTX 4070 Ti 12 GB.

| Resolution | Preset | Frame p50 | p95 | GT p50 | RT p50 | GPU p50 | VRAM |
|---|---|---|---:|---:|---:|---:|---:|---:|
| 1600×900 | Quality (100 %) | 7.46 | 8.17 | 4.25 | 7.45 | 6.85 | 5.52 GB |
| 1600×900 | Performance (67 %) | 6.27 | 7.28 | 4.45 | 6.26 | 5.58 | 5.29 GB |
| 2560×1440 | Quality (100 %) | 11.33 | 12.08 | 4.33 | 11.32 | 10.62 | 6.34 GB |
| 2560×1440 | Performance (67 %) | 7.98 | 8.76 | 4.29 | 7.97 | 7.26 | 5.77 GB |
| 2560×1440 | Custom (50 %) | 7.05 | 7.75 | 4.47 | 7.05 | 6.21 | 5.53 GB |

- 1600×900: **7.46 → 6.27 ms (−16 %, 134 → 159 FPS)**.
- 1440p: **11.33 → 7.98 ms (−30 %, 88 → 125 FPS)**; 50 % gives **7.05 ms (~142 FPS)**.
- GPU is the limiter at native 1440p (10.6 ms); at 50 % the frame approaches the ~6–7 ms
  RT/CPU floor (GT 4.5 ms).
- VRAM peaks at 6.3 GB on 12 GB; no saturation. The earlier 11.5 GB figure was PoE2 sharing the
  GPU.
- Run-to-run GPU clock warm-up moves an identical scene by up to ~1 ms; paired runs are used.

## Native Quality budget (1440p)

| Variant | Frame p50 | GPU p50 | Delta |
|---|---:|---:|---:|
| Baseline Quality | 11.33 ms | 10.62 ms | — |
| Lumen GI + reflections off | 10.24 ms | 9.47 ms | −1.09 ms |
| Shadows off | 10.66 ms | 9.92 ms | −0.67 ms |
| Volumetrics off | 10.62 ms | 9.77 ms | −0.71 ms |

Each Lumen/shadow/volumetric knob is under 1.1 ms and removes a visible feature. The remaining
~8 ms is the deferred base pass, TSR, post-processing and draw submission. The practical native
lever is the internal-resolution preset, not those knobs. Diagnostics used `[SystemSettings]`
because scalability overrides `-ExecCmds` for these CVars; they are not shipped.

## DLSS and FSR (ADR-0035)

NVIDIA DLSS 4.5 (v8.9.0) and AMD FSR 4.1.2 are installed and exposed in the same Graphics tab.
The dropdown lists TSR always, then DLSS/FSR only when the plugin and hardware support them.
Applying one disables the other; TSR remains the default.

| Upscaler @ 67 % | 1600×900 frame / GPU | 2560×1440 frame / GPU |
|---|---:|---:|
| TSR | 6.27 / 5.58 ms | 7.98 / 7.26 ms |
| DLSS 4.5 | 6.22 / 5.48 ms | 7.64 / 6.78 ms |
| FSR 4.1.2 (patched, 3.1 provider) | 6.09 / 5.26 ms | 7.42 / 6.61 ms |

**TAA native** is also selectable: at 1440p 100 % it runs **9.85 ms / GPU 9.13** versus TSR
11.33 / 10.62 (−13 %), with more aliasing/ghosting. It is an option, not the default. The pattern
is the same at 1600×900; TSR remains the authored AA and the default.

## Frame Generation (DLSS-G, experimental, off by default)

| Configuration (1440p) | Base frame p50 | Presented FPS p50 | GPU p50 |
|---|---:|---:|---:|
| DLSS 67 % without FG | 7.64 ms | 125 | 6.78 ms |
| DLSS 67 % + FG 2X | 14.33 ms | 139.7 | 10.68 ms |
| DLSS 50 % + FG 2X | 13.54 ms | 148.3 | 9.87 ms |

DLSS-G was implemented and verified (`FStreamlineD3D12DXGISwapchainProvider` active, 2X mode),
but the display is **143 Hz**, so presented FPS saturates around 140–148 while the base frame is
paced to half the refresh (latency doubles). The 4070 Ti has no 1440p Lumen headroom for FG's
~3.4 ms GPU cost. The StreamlineDLSSG plugin is therefore **disabled by default** (it also adds
~2.8 ms when loaded with FG off); enabling it in the editor exposes the experimental toggle.
On a 240 Hz+ display the 2X path can present up to ~240 from a ~120 base. See ADR-0036.

- All three upscalers are **within 0.2 ms at 1600×900 and 0.6 ms at 1440p**. FSR is marginally ahead
  in this run, then DLSS, then TSR; the gap is inside run-to-run variance, not a product ranking.
- **FSR plugin patch**: the stock UE 5.8 build asserts in
  `FFXD3D12Backend::GetAvailableVRAM()` during loading-screen passes because the D3D12 adapter is
  not chosen yet. `Docs/patches/fsr-4.1.2-ue5.8.2-adapter-guard.patch` guards `HasAdapter()` and
  returns `MAX_uint64`; FSR Frame Generation and its swapchain are disabled.
- **DLSS** is functional (NGX log: `SrcRect 1072x603 -> DestRect 1600x900`, Quality mode) and
  competitive at both resolutions. No preset forces it.
- UI: `production/evidence/render-upscaler-tsr.png`, `render-upscaler-dlss.png`,
  `render-upscaler-fsr.png`. Selecting DLSS/FSR flips `r.NGX.DLSS.Enable` /
  `r.FidelityFX.FSR.Enabled` exclusively.

## Tests

`Automation RunTests Lamplighter`: **85/85**, including the new
`Lamplighter.Settings.PresetScaleMapping` (Quality↔100, Performance↔67, FSR quality modes,
everything else Custom).

## Caveats

- TSR at 67 % must be visually checked on foliage, torches and the voxel grid at 16:9, 21:9 and
  4:3 before release; Quality remains the default for visual sign-off.
- DLSS 4.5 and FSR 4.1.2 are optional local installs (ADR-0035). The FSR plugin needs the
  UE 5.8.2 adapter-guard patch after every reinstall.
- **Never benchmark with a GPU-heavy game in the background.** PoE2 alone invalidated the first
  1440p pass (14–43 FPS and 11.5 GB VRAM instead of 88–125 FPS and 6.3 GB). Close it and check
  `nvidia-smi` before recording numbers.
