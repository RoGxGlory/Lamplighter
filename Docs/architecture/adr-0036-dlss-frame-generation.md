# ADR-0036 — DLSS Frame Generation (experimental, off by default)

- **Status:** Accepted (2026-12-12) — implemented, disabled by default
- **Deciders:** user, technical director
- **Related:** ADR-0035, PERF-07/10, `production/evidence/render-presets-2026-12-12.md`

## Context

The user asked why Frame Generation was not implemented and accepted a small latency increase for
more presented frames. The machine is an RTX 4070 Ti 12 GB on a **143 Hz** 2560×1440 display.

The Streamline DLSS-G plugin (v8.9.0) and Reflex are installed. FSR Frame Generation is also
present but was unstable on UE 5.8.2 and its swapchain provider blocked DLSS-G; it stays disabled.

## Decision

1. Implement DLSS Frame Generation through the official `UStreamlineLibraryDLSSG` Blueprint
   library (loaded by reflection, no hard project dependency):
   - `SetDLSSGMode(On2X)` + `SetReflexMode(Enabled)` when enabled;
   - direct `r.Streamline.DLSSG.Enable=1` / `FramesToGenerate=1` fallback;
   - exposed as an experimental toggle in the Graphics tab, only when the plugin and an
     RTX 40/50 GPU are present; it forces DLSS Super Resolution.
2. **Disable the StreamlineDLSSG plugin in `Lamplighter.uproject` by default.** Loading it
   registers the Streamline swapchain proxy and costs ~2.8 ms even when FG is off. The code and
   the toggle remain; enabling the plugin in the editor exposes the feature.
3. Patch the FSR plugin so its DXGI swapchain provider is not registered when
   `r.FidelityFX.FI.OverrideSwapChainDX12=0` (`Docs/patches/…`). This lets Streamline own the
   swapchain when DLSS-G is enabled; FSR upscaling still works.
4. FG is **off by default** and `FrameGeneration=False` in the saved settings.

## Measured (RTX 4070 Ti, 2560×1440, 143 Hz display)

| Configuration | Base frame p50 | Presented FPS p50 | GPU p50 |
|---|---:|---:|---:|
| DLSS 67 % without FG | 7.64 ms | 125 (base) | 6.78 ms |
| DLSS 67 % + FG 2X | 14.33 ms | **139.7** | 10.68 ms |
| DLSS 50 % + FG 2X | 13.54 ms | **148.3** | 9.87 ms |

- The swapchain now reports `FStreamlineD3D12DXGISwapchainProvider`, and FG is active.
- The **display is 143 Hz**, so presented FPS saturates at ~140–148. The base frame is paced to
  half the refresh, doubling input latency; the no-FG 125 FPS has a 7.6 ms base.
- FG's GPU work is ~3.4 ms; at 1440p Lumen the 4070 Ti has no headroom, so the base rate drops
  instead of the presented rate rising.
- On a **240 Hz+ display** the same 2X mode could present up to ~240 from a ~120 base; the
  feature is ready for that case. On this 143 Hz screen it is a latency loss for ~15 FPS.

## Why other UE5 games show 240–300 FPS

- They use **240/300 Hz monitors**; above the panel refresh, extra frames are not displayed.
- They render at 1080p or a lower internal resolution, with DLSS/FSR performance modes, often
  without Lumen/ray tracing and with reduced shadows/LODs. "4K max settings 240 FPS" is usually
  frame generation or marketing, not native rendering.
- Frame Generation is designed for **GPU headroom / CPU-bound** cases. At 1440p Lumen on a
  4070 Ti the GPU is the limiter, so FG cannot add frames without cutting the base rate.

## Consequences

- Normal players keep the fast no-FG path; no Streamline present-hook overhead.
- A 240 Hz+ owner can enable `StreamlineDLSSG` in the editor, set Frame Generation in Graphics,
  and use DLSS 50–67 %. Re-test in a packaged build; the editor executable's present path is
  heavier than a shipping build.
- FSR Frame Generation remains disabled (crash/6 FPS on this patch; see ADR-0035).
- If a future driver/engine fixes the Streamline present overhead, revisit enabling the plugin by
  default.

## Alternatives

- **Ship FG enabled by default**: rejected; 143 Hz cap + base latency + 2.8 ms plugin overhead.
- **FSR FG**: rejected; unstable, slow, and its provider conflicts with DLSS-G.
- **No FG code**: rejected; the user asked for it and the implementation is ready for 240 Hz.
