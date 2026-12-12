# ADR-0035 — DLSS and FSR upscalers alongside TSR

- **Status:** Accepted (2026-12-12)
- **Supersedes/extends:** `adr-0034-render-presets-tsr.md` (adds the external upscalers it reserved)
- **Deciders:** user, technical director
- **Related:** PERF-06/07, `production/evidence/render-presets-2026-12-12.md`

## Context

ADR-0034 shipped Quality/Performance presets with TSR because no DLSS or FSR plugin was installed.
The user then asked to install **NVIDIA DLSS** and **AMD FSR** and expose them from the settings
screen. The machine is an RTX 4070 Ti (driver 621.24), Windows, DX12/SM6, with an **installed**
UE 5.8.2 build (`Engine/Build/InstalledBuild.txt`).

Available packages:

- NVIDIA DLSS 4.5 plugin **v8.9.0** for UE 5.8 (`2026.10.16_ue5.8_dlss4.5plugin_v8.9.0.zip`),
  engine version 5.8.0, precompiled Win64 binaries.
- AMD FSR Upscaling plugin **v4.1.2** for UE 5.3-5.8 (`FSR-580` payload), with precompiled
  binaries built against UE 5.8.0.

## Decision

1. **DLSS 4.5** is installed in `Engine/Plugins/Marketplace/DLSS` with its Streamline/NGX
   companions. The project enables it as an **optional** plugin.
2. **FSR 4.1.2** is installed as a **project plugin** at `Plugins/FSR` (git-ignored, 1.16 GB),
   because the engine is an installed build and cannot compile Marketplace plugin source. The
   project enables it as an **optional** plugin. Only the `FSR-580` payload is installed; the movie
   pipeline plugin is not.
3. **FSR compatibility patch** (`Docs/patches/fsr-4.1.2-ue5.8.2-adapter-guard.patch`): UE 5.8.2
   can call the FSR temporal upscaler during loading-screen passes before the D3D12 adapter is
   chosen. The stock plugin dereferences a null `ChosenAdapter` and asserts in
   `FFXD3D12Backend::GetAvailableVRAM()`. The patch returns `MAX_uint64` when
   `FD3D12DynamicRHI::HasAdapter()` is false: no assert, and the upscaler does not tear down its
   context every frame. It also skips registering the FSR DXGI swapchain provider when
   `r.FidelityFX.FI.OverrideSwapChainDX12=0`, so Streamline can own the swapchain when DLSS-G is
   enabled. FSR Frame Generation and its swapchain override are disabled; only upscaling is used.
   Frame Generation is evaluated separately in ADR-0036.
4. **Settings model**: `Upscaler` = 0 TSR, 1 DLSS, 2 FSR, persisted in
   `[Lamplighter.GameSettings]`. The Graphics tab lists TSR always and DLSS/FSR only when
   `UGameSettingsSubsystem::IsUpscalerAvailable()` confirms the plugin plus hardware support.
   Only one external upscaler is ever enabled: applying a setting disables the other first.
5. **Renderer mapping**:
   - common: `r.AntiAliasingMethod=4`, `r.TemporalAA.Upsampling=1`;
   - TSR: `r.ScreenPercentage=<scale>`;
   - DLSS: `r.ScreenPercentage=<scale>` + `r.NGX.DLSS.Enable=1` (via the plugin's `EnableDLSS`
     when its Blueprint library is loaded, CVar fallback otherwise);
   - FSR: `r.FidelityFX.FSR.QualityMode` mapped from the scale (100 Native AA, 67 Quality,
     59 Balanced, 50 Performance) + `r.FidelityFX.FSR.Enabled=1`, provider forced to FSR 3.1 on
     non-RDNA hardware (`r.FidelityFX.FSR.RequestProvider=3`).
6. **Defaults stay TSR / Quality**. The plugins are optional: a machine without them starts with
   TSR and the menu hides the missing entries.

## Measured (RTX 4070 Ti, deterministic scene, no background game)

An early pass had **Path of Exile 2 running in the background**; its DLSS 12.6/10.1 ms, FSR
7.4/6.4 ms and 11.5 GB VRAM figures are invalid. The table below is the clean pass (PoE2 closed,
`nvidia-smi` checked).

| Upscaler @ 67 % | 1600×900 frame / GPU | 2560×1440 frame / GPU |
|---|---:|---:|
| TSR | 6.27 / 5.58 ms | 7.98 / 7.26 ms |
| DLSS 4.5 | 6.22 / 5.48 ms | 7.64 / 6.78 ms |
| FSR 4.1.2 (patched, 3.1 provider) | 6.09 / 5.26 ms | 7.42 / 6.61 ms |

- The three upscalers are **within 0.2 ms at 1600×900 and 0.6 ms at 1440p**; FSR is marginally
  ahead in this run, then DLSS, then TSR. The gap is inside run-to-run variance, not a product
  ranking.
- 1440p native Quality (TSR 100 %) is 11.33 ms frame / 10.62 ms GPU (~88 FPS); 67 % is 7.98 ms
  (~125 FPS); 50 % is 7.05 ms (~142 FPS).
- Peak VRAM is **5.2–6.3 GB** on the 12 GB card. No saturation, no eviction.
- TSR remains the default (no extra install, stable); DLSS/FSR are selectable for image quality
  and platform coverage.

## Consequences

- `Plugins/FSR` and the engine Marketplace DLSS install are **not in Git**; a fresh clone must
  install them (versions above) and apply the FSR patch for FSR to appear.
- Plugin updates overwrite the FSR patch; reapply it or keep the patched source.
- DLSS/FSR require DX12 and the plugin binaries in packaged builds; the settings fall back to TSR
  when the CVars/classes are absent.
- FSR 4 ML upscaling is AMD-only; the RTX path uses analytical FSR 3.1.6 inside the 4.1.2 plugin.
- Licenses: DLSS under NVIDIA's plugin license, FSR under MIT (see the downloaded packages).

## Alternatives considered

- **TSR only** (ADR-0034): no requested DLSS/FSR; superseded by the user's request.
- **FSR unpatched**: reproducible assertion on UE 5.8.2; rejected.
- **FSR Frame Generation enabled**: custom swapchain + `frameTimeDelta` warning; not needed for
  upscaling and caused 6 FPS; disabled.
- **DLSS forced by default**: no measured advantage over TSR large enough to change the default;
  rejected in favour of an explicit choice.
- **Committing the 1.16 GB FSR plugin**: no; optional local install with a patch file.
