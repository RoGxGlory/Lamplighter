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
   context every frame. FSR Frame Generation and its D3D12 swapchain override are disabled in
   `Config/DefaultEngine.ini` (`[FSR]` + `[ConsoleVariables]`); only upscaling is used.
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

## Measured (RTX 4070 Ti, 1600×900, deterministic scene, 197 chunks)

| Upscaler @ 67 % | Frame p50 | GPU p50 | Notes |
|---|---:|---:|---|
| TSR | **6.50 ms** | **5.94 ms** | Best at this resolution; default |
| FSR (patched, 3.1 provider) | 7.38 ms | 6.39 ms | Functional; ~0.9 ms slower than TSR |
| DLSS (default preset K) | 12.59 ms | 10.11 ms | Transformer cost dominates at 900p |
| DLSS (preset M + engine exposure) | 11.88 ms | 8.24 ms | Faster than K, still slower than TSR |

Conclusion: at 1600×900 the built-in TSR is the performance choice on this GPU. DLSS/FSR remain
available for image-quality comparisons, 4K, and non-NVIDIA hardware; they are not forced by any
preset. The UI exposes them explicitly.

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
- **DLSS forced by default**: slower than TSR at 1600×900; rejected.
- **Committing the 1.16 GB FSR plugin**: no; optional local install with a patch file.
