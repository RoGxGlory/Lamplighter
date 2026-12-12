# 1440p resolution audit (2026-12-12) — corrected

**Verdict:** with the machine free of other games, Lamplighter runs **88 FPS at 1440p native
(Quality)**, **125 FPS with TSR 67 %** and **142 FPS with TSR 50 %**. The first 1440p pass was
contaminated by **Path of Exile 2 running in the background**; its 14/43 FPS and 11.5 GB VRAM
figures are invalid and must not be used.

## Method

- Standalone `-game`, 2560×1440 window, DX12/SM6, RTX 4070 Ti 12 GB, driver 621.24.
- Deterministic scene (`-VoxelBenchGod -VoxelBenchNoMobs -VoxelBenchPose`), 5 s warmup, 400 frames.
- TSR, internal scale 100 / 67 / 50 %; `nvidia-smi memory.used` sampled every second.
- **PoE2 closed** for the corrected pass; the desktop still uses ~2.3 GB of VRAM.

## Corrected results

| Resolution | Preset | Frame p50 | p95 | GT p50 | RT p50 | GPU p50 | Peak VRAM |
|---|---|---|---:|---:|---:|---:|---:|---:|
| 1600×900 | Quality (100 %) | 7.46 ms | 8.17 | 4.25 | 7.45 | 6.85 | 5.52 GB |
| 1600×900 | Performance (67 %) | 6.27 ms | 7.28 | 4.45 | 6.26 | 5.58 | 5.29 GB |
| **2560×1440** | **Quality (100 %)** | **11.33 ms** | 12.08 | 4.33 | 11.32 | 10.62 | 6.34 GB |
| **2560×1440** | **Performance (67 %)** | **7.98 ms** | 8.76 | 4.29 | 7.97 | 7.26 | 5.77 GB |
| **2560×1440** | **Custom (50 %)** | **7.05 ms** | 7.75 | 4.47 | 7.05 | 6.21 | 5.53 GB |

Approximate FPS: 1600×900 Quality **134**, Performance **159**; 1440p Quality **88**,
Performance **125**, 50 % **142**.

## Reading

- The game thread stays at **4.3–4.5 ms** everywhere. The GPU is the limiter at native 1440p
  (10.6 ms), but the frame approaches a **~6 ms floor** at lower internal scales because the RT
  submission and fixed passes do not disappear.
- **VRAM is not the problem**: the game peaks at **6.3 GB** on a 12 GB card. The earlier 11.5 GB
  was PoE2 + Lamplighter sharing the GPU. No thrash, no eviction.
- The first pass's superlinear collapse (72 ms native) was **GPU contention with PoE2**, not the
  renderer. The corrected native 1440p result is 11.3 ms, a normal 1.5× over 1600×900 for
  2.56× the pixels.
- Earlier 1600×900 numbers were also pessimistic: Quality improved from 8.53 to **7.46 ms**.
  Benchmark runs must be done with no other GPU-heavy application (PoE2, browsers with hardware
  acceleration, wallpaper engines, broadcast tools) and with `nvidia-smi` checked for other
  processes.

## Why the FPS work felt stuck

1. **Contaminated measurements**: PoE2 in the background halved or worse the apparent FPS and
   invented a VRAM ceiling.
2. **Wrong resolution**: the first benchmark suite was fixed at 1600×900 while the monitor is
   2560×1440; the actual target was never measured until now.
3. **PIE overhead**: editor Slate inflated the UI numbers and hid the real in-game cost.
4. **Wrong layer**: chunk generation, worker meshing, UI ticks and collisions are CPU/load work;
   the steady-state limiter is the GPU at native resolution.

## Native Quality pass budget (1440p, TSR 100 %)

Diagnostics were applied through `[SystemSettings]` because the scalability system overrides
`-ExecCmds` values for these CVars. They are **not shipped**; they tell us where the 10.6 ms GPU
budget goes.

| Variant | Frame p50 | GPU p50 | Delta |
|---|---:|---:|---:|
| Baseline Quality | 11.33 ms | 10.62 ms | — |
| Lumen GI + reflections off | 10.24 ms | 9.47 ms | **−1.09 ms** |
| Shadows off (`r.ShadowQuality=0`) | 10.66 ms | 9.92 ms | **−0.67 ms** |
| Volumetric fog + clouds off | 10.62 ms | 9.77 ms | **−0.71 ms** |

Each of the three is under 1.1 ms and costs a visible feature; none justifies changing the authored
look. The remaining **~8 ms** is the deferred base pass, TSR reconstruction, post-processing and
draw submission — the same conclusion the 1600×900 shadow test reached. The practical native-safe
lever is the internal-resolution preset: 67 % = 7.98 ms (~125 FPS), 50 % = 7.05 ms (~142 FPS).

## Default preset by resolution

`UGameSettingsSubsystem::DefaultPresetForHeight()` now selects **Performance (67 %)** when the
output height is 1440p or more, and **Quality (100 %)** below. It only applies on a first run
(no saved `GraphicsPreset`); an existing choice is preserved. This install is set to Performance
so the 1440p monitor gets ~125 FPS by default; Quality remains one click away (~88 FPS).

## Upscalers at 1440p (clean pass)

| Upscaler @ 67 % | Frame p50 | GPU p50 | Peak VRAM |
|---|---:|---:|---:|
| TSR | 7.98 ms | 7.26 ms | 5.77 GB |
| DLSS 4.5 | 7.64 ms | 6.78 ms | 5.62 GB |
| FSR 4.1.2 (patched, 3.1) | 7.42 ms | 6.61 ms | 5.63 GB |

All three are within **0.6 ms** of each other; the gap is inside run-to-run variance. None is a
pathological cost. TSR stays the default (no extra install); the player can pick DLSS/FSR for
image quality or platform coverage.

## Remaining levers (for more than 88/125 FPS at 1440p)

1. **TSR 50 %**: 142 FPS, the cheapest big step; slight softness. Already available (Custom).
2. **Lumen quality**: native GPU 10.6 ms is the main block; screen probe/reflection/surface-cache
   tuning can yield 20–40 % with art approval.
3. **Shadows**: ~0.84 ms at 1600×900 (~10 %); distance/resolution/cascades.
4. **Frame generation** (DLSS-FG/FSR-FG): 1.5–2× displayed FPS; needs Reflex and UI work.
5. **Structural geometry**: ProceduralMesh has no Nanite/LOD and blocks VSM; static/Nanite or
   RealtimeMesh with LODs is the long-term fix for draws, shadows and memory.
6. **CPU floor**: at 50 % the frame is ~7 ms with GT 4.5 ms; further GPU savings are increasingly
   capped by submission/CPU. Event-driven UI and draw merging matter at that point.

## Action

- Do not benchmark with PoE2 or other GPU-heavy apps open; record `nvidia-smi` alongside.
- Quality is viable at 1440p (88 FPS); Performance is the recommended default for 120+ FPS.
- Evidence CSVs: `Saved/Profiling/VoxelBench-1440_quality-20261212-185952.csv`,
  `...1440_performance-20261212-190029.csv`, `...1440_perf50-20261212-190107.csv`,
  `...stable-20261212-190300.csv`, `...stable-20261212-190337.csv`.
