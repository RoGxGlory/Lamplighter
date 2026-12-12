# Lamplighter — full performance and defect audit (2026-12-12)

**Build audited:** `1bf4654` (`fix: guarantee safe spawn and complete chunk publication`), UE 5.8.2,
Win64 Development, PIE, editor window forced to the foreground and verified by window handle.
**Scope:** voxel pipeline, spawning/mobs, rendering, UI, save/load, per-frame systems.
**Method:** CsvProfiler captures (steady state with and without stat overlays), fixed-route
VoxelBench, log analysis, and source review. Raw files are listed in Appendix A.

**Status (2026-12-12):** Phase A landed in `d5ed132` — D1 (StateTree), D2 (PIE release gate),
D3 (mesh publication), D5 (mob placement/controllers) and D6 (degenerate triangles) are fixed and
validated; see `production/evidence/phase-a-correctness-2026-12-12.md`. D4 (bounded async collision
cook) remains parked. D7–D13 are the Phase B/C performance targets below.

> The editor must be focused during every capture. An unfocused PIE throttles to ~30 FPS and
> invalidates the numbers. The focus routine used here is `ShowWindow(SW_MAXIMIZE)` +
> `SetForegroundWindow(MainWindowHandle)`, verified with `GetForegroundWindow`; `WScript.Shell
> .AppActivate("Lamplighter - Unreal Editor")` is not reliable and must not be used alone.

## 1. Executive summary

| Area | Measured | Verdict |
|---|---|---|
| Steady frame | 9.03 ms mean, p50 8.83, p95 10.40, p99 11.01 | OK for 60 FPS, no headroom for 120 |
| Game thread | 7.48 ms | UI/Slate consumes ~4.1 ms of it |
| Render thread | 7.77 ms (p95 10.39) | Balanced with GPU |
| GPU | 7.55 ms (p95 9.29) | ~1.4 MP PIE viewport, Epic/Lumen |
| Draw calls | p50 1072 (shadow 593, Slate 132, base 69, velocity 68) | Too many; shadows dominate |
| Primitives | p50 4.76 M | High; no LOD |
| Streaming route | p95 17.32, p99 26.03, 5.3 % > 16.7 ms | Spiky: mesh publication + generation |
| Initial load | ~8.7 s (197 chunks, 22.6 chunks/s) | Too slow |
| Correctness | 97 Error / 988 Warning lines; StateTree broken, 793 degenerate triangles, 87 mesh repairs | Not shippable as-is |

Steady state is acceptable for 60 FPS. The problems are **streaming spikes**, **load time**, and
**correctness defects** (StateTree, collision triangles, mesh publication, mob placement).

## 2. Steady-state frame budget

Capture without stat overlays, 8 s, 2070 frames, rows after warm-up:

| Stat | Mean | p50 | p95 | p99 | Max |
|---|---:|---:|---:|---:|---:|
| FrameTime | 9.03 | 8.83 | 10.40 | 11.01 | 31.61 |
| GameThreadTime | 7.48 | 7.30 | 8.80 | 9.86 | 31.28 |
| RenderThreadTime | 7.77 | 8.74 | 10.39 | 11.04 | 13.57 |
| GPUTime | 7.55 | 8.05 | 9.29 | 9.76 | 12.06 |
| RHIThreadTime | 3.45 | 3.35 | 4.43 | 5.02 | 6.33 |

### Game-thread hotspots (mean / p95, ms)

| Item | Mean | p95 | Share of GT |
|---|---:|---:|---:|
| **UI** | **2.67** | **3.33** | **36 %** |
| **Slate DrawPrePass** | **1.39** | **1.86** | **19 %** |
| EventWait (frame sync, not work) | 1.10 | 3.14 | — |
| CharacterMovement | 0.62 | 1.04 | 8 % |
| TickActors | 0.53 | 0.75 | 7 % |
| Animation | 0.29 | 0.41 | 4 % |
| EndOfFrameUpdates | 0.23 | 0.31 | 3 % |
| Slate TickPlatform | 0.20 | 0.27 | 3 % |
| ViewportMisc | 0.16 | 0.20 | 2 % |
| Tickables / DeferredTick / WorldTickMisc | ~0.15 each | ~0.20 | ~6 % |
| AIPerception | 0.05 | 0.08 | <1 % |
| Physics (GT) | 0.05 | 0.07 | <1 % |

**UI + Slate = 4.06 ms of actual game-thread work (≈54 % excluding waits).** This is the largest
single CPU opportunity. Source review found per-frame invalidations:

- `UCombatFeedbackWidget::NativeTick` calls `SetRenderOpacity` and `SetVisibility` on
  `DamageOverlay` **every frame**, even when the overlay is collapsed and opacity is 0.
- `UInventoryWidget::NativeTick` calls `UpdateThreat`, which writes `ThreatBorder->SetBrushColor`
  every frame while the inventory is visible.
- The Blueprint HUD (health/hotbar) is not measured separately; it likely accounts for most of the
  remaining UI/Slate cost.

### Render-thread hotspots (mean / p95, ms)

| Item | Mean | p95 |
|---|---:|---:|
| RenderOther | 2.08 | 2.55 |
| EventWait/Visibility (wait) | 1.99 | 4.49 |
| EventWait (total) | 1.33 | 3.37 |
| RDG_CollectResources | 0.66 | 0.79 |
| RenderThreadOther | 0.49 | 0.62 |
| RenderLighting | 0.46 | 0.61 |
| RenderShadows | 0.34 | 0.45 |
| RenderPostProcessing | 0.21 | 0.26 |
| RDG / RDG_Execute | 0.51 combined | ~0.67 |
| RenderBasePass | 0.05 | 0.07 |

The render thread is mostly **waiting on the GPU/visibility**, not doing heavy pass CPU work.
The GPU is the render limit at ~7.5 ms.

## 3. Streaming and load

Fixed flying route, 4573 frames:

| Stat | Mean | p50 | p95 | p99 | Max |
|---|---:|---:|---:|---:|---:|
| FrameMs | 9.51 | 8.33 | 17.32 | 26.03 | 90.13 |
| **MeshMs** | **4.22** | **4.56** | **11.27** | **14.29** | **16.65** |
| **GenerationMs** | **0.62** | 0.00 | **6.04** | **6.20** | **7.22** |
| StreamingMs | 0.02 | 0.00 | 0.00 | 0.00 | 10.13 |
| Pending generation | 5.3 | 0 | 49 | 106 | 128 |

- 5.3 % of frames exceed 16.7 ms, 0.1 % exceed 33.3 ms during the route.
- The burst after each teleport leaves ~100–128 chunks pending; the frame cost is dominated by
  **mesh publication + collision cook (MeshMs)** and **chunk generation (GenerationMs)**.
- **Initial load** (menu → game, loading screen): 197 chunks in ~8.7 s (41.8 s → 50.5 s in the
  log), ~22.6 chunks/s, ~44 ms of effective cost per chunk.
- In direct PIE the stable build releases the player after 33 ms because
  `ReleasePlayerAfterLoad` treats “no loading screen” as “ring loaded”. The ring then continues
  to stream with inline neighbour remeshes, which is why direct-PIE load can take ~30 s at 8 FPS.
  This is a defect, not just a test artifact.

## 4. Rendering and GPU

| Metric | p50 | p95 |
|---|---:|---:|
| RHI DrawCalls | 1072 | 1101 |
| PrimitivesDrawn | 4.76 M | 5.01 M |
| DrawCall/ShadowDepths | 593 | 611 |
| DrawCall/SlateUI | 132 | 132 |
| DrawCall/Basepass | 69 | 72 |
| DrawCall/RenderVelocities | 68 | 71 |
| DrawCall/BeginOcclusionTests | 62 | 62 |
| DrawCall/Lights | 11 | 11 |
| GPUSceneInstanceCount | 5101 | 5101 |

- **Shadows are ~55 % of all draw calls.** Chunk meshes are movable ProceduralMesh components and
  are rendered into every shadow cascade; VSM is disabled (`r.Shadow.Virtual.Enable=0`) because
  non-Nanite procedural meshes overflow the VSM queue.
- Base pass is only 69 draws, so frustum culling works; the shadow pass is the outlier.
- 4.76 M primitives with no chunk LOD. At 1080p the GPU cost will be materially higher than the
  1280×720 class capture (PIE viewport ~1.4 MP).
- Lumen, hardware ray tracing, Substrate, MegaLights and distance fields are all enabled. Lumen is
  mandatory per ADR-0001; the other knobs need a target-resolution measurement before tuning.

## 5. Correctness and stability defects

| # | Severity | Defect | Evidence | Fix |
|---|---|---|---|---|
| D1 | **P0** | Mob StateTree components have no asset and no context actor | 29 × “State Tree asset is not set”, 32 × “Could not find context actor”, 40 × StopLogic warnings in one session | Author and assign a StateTree, or remove `UStateTreeAIComponent` until it exists; native AI must be authoritative. Add “no LogStateTree errors” to the mob test gate. |
| D2 | **P0** | Direct PIE releases the player before the ring is loaded | “render ring loaded” 33 ms after “spawn ready” in the log; direct-PIE streaming then runs at 8 FPS and takes ~30 s | Release only when `IsWorldLoadComplete()` or a real timeout; never treat “no loading screen” as loaded. Log “ring loaded” only on true completion. |
| D3 | **P0** | Async mesh publication can leave chunks without a mesh | 87 × “chunk has no mesh; rebuilding synchronously” in one session | Track in-flight mesh jobs per chunk; never drop a stale result without a re-queue; audit must skip in-flight jobs; add a completeness test (every active chunk has a section after N frames). The drafted patch already adds the audit skip. |
| D4 | **P0** | Async collision cooking is not safe | **Crashed PIE** with `Array index out of bounds: 7732 into an array of size 7732` in `ProceduralMeshComponent`/Chaos during `ApplyMeshData`; full callstack and revert in `production/evidence/phase-b-async-cook-crash-2026-12-12.md`. Earlier bounded experiment also produced 49 not-ready chunks and 8 FPS. | Do not retry async cook on `UProceduralMeshComponent`. Keep sync cooking, or build a dedicated voxel collision representation (heightfield/boxes/custom trimesh) first. The height-bounded/worker-generation parts may be re-landed separately. |
| D5 | **P0** | Mob spawn placement lacks capsule unstuck and some mobs have no controller | Stable build only floor-traces; RockElemental_1/_2 had no controller; the drafted patch adds `PlaceMobOnFloor` | Land the capsule-overlap step-up, ensure controllers for all non-Angel/Eye mobs, and test no overlap with terrain and movement over 2 s. |
| D6 | **P0** | 793 Chaos “degenerate triangle” warnings from collision cooking | `LogChaos: Warning: Degenerate triangle` ×793 in one session | Sanitize the index buffer (drop zero-area triangles) before collision creation; add a mesher test that fails on degenerate triangles. Faster cook and no warning spam. |
| D7 | P1 | 192-height chunks for ~76-block terrain | Terrain 73–82 blocks, average 76.6; chunk height 192 → ~60 % empty layers | Bound generation/mesh/snapshot loops by the chunk’s max solid Z; keep 192 storage if needed for the 192-height plan. Expected 30–50 % less snapshot/culling work. |
| D8 | P1 | Synchronous chunk delta IO on the game thread | `LoadChunkDelta` reads during generation; `SaveChunkDelta` writes on unload | Async read/write with revision checks; fold delta loading into worker generation. |
| D9 | P1 | Per-frame traces and input binding scans | `UpdateTargetBlockHighlight` line trace every tick; `UpdateMeleeInputConsumption` calls `FindMeleeTarget` every tick; `Ensure*` checks every tick | 10–20 Hz throttles or event-driven updates; bind once and cache the target. |
| D10 | P1 | Mob assets load on demand at spawn | 11 × “Waiting on static mesh … before playing” for EyeElemental meshes | Preload mob assets during the loading screen; report readiness in load complete. |
| D11 | P2 | Mass subsystem ticks with no visible use | “Mass Total Frame Time 0.90 ms” in the dump | Confirm Mass usage; disable/trim the plugin if unused. |
| D12 | P2 | Input latency is 32–43 ms in PIE | CsvProfiler `InputLatencyTime` p50 36.5, p95 41.7 | Validate in a packaged build; check VSync/frame pacing/editor overhead. Do not tune from PIE alone. |
| D13 | P2 | `stat` overlays pollute measurements | Stat capture adds ~0.9 ms GT and 196 Slate draw calls | Always `stat none` and recapture before attributing costs to UI. |

## 6. Mob audit (stable build)

- 19 mobs alive at capture; positions changed over consecutive samples (e.g. Spider_C_0 moved
  from `(-1739, 5390)` to `(-1666, 5424)`; Creeper_C_4 from `(-3334, -1650)` to `(-3305, -1629)`),
  so the native 10 Hz wander/chase loop does move mobs. Instantaneous `velocity.size()` is often 0
  between 10 Hz input updates, which is expected.
- **3 mobs had no controller** (`RockElemental_C_1`, `RockElemental_C_2`, `WeepingAngel_C_0`).
  Angel and Eye are self-driven by design; the two RockElementals are a defect. Ensure
  `SpawnDefaultController` succeeds for every non-custom mob.
- **StateTree is broken for every controlled mob** (D1). Native AI hides the failure, but the
  architecture and log have a hole.
- **Spawn placement** in the stable build only requires a floor hit; it does not run a capsule
  overlap/step-up. The drafted `PlaceMobOnFloor` (in the saved patch) fixes this and is the
  correct landing point. Test: 0 mobs with a blocking overlap at spawn, 0 below the world, at
  least 10 mobs with XY displacement > 50 UU over 3 s.
- Spawn gating on `IsWorldLoadComplete()` and the real floor trace are already in `1bf4654`.

## 7. Ranked opportunities

| Rank | Opportunity | Estimated gain | Effort | Risk |
|---|---|---|---:|---:|---|
| 1 | Event-driven UI, cache opacity/visibility/brush, throttle threat rim, consolidate HUD | GT −1.5 to −2 ms | M | Low |
| 2 | Remove per-frame traces/binding scans (highlight, melee target, Ensure*) | GT −0.2 to −0.4 ms | S | Low |
| 3 | Fix StateTree + remove unused Mass tick | GT −0.9 ms, no log spam | S | Low |
| 4 | Bound chunk loops by max solid Z (terrain avg 76.6 vs 192) | Generation/mesh −30–50 % | M | Low |
| 5 | Worker terrain generation (VOX-04a, already drafted behind a CVar) | Generation p95 6 → <1 ms | M | Medium |
| 6 | Safe bounded async collision cook + collision-ready gate | Mesh p95 11 → ~5 ms; load 8.7 → 4–5 s | L | High |
| 7 | Sanitize degenerate triangles | Faster cook, no 793 warnings | S | Low |
| 8 | Shadow distance/`CastShadow` on far chunks + chunk LOD | −300 to −500 draw calls; GPU −1–2 ms | M | Medium |
| 9 | Merge chunk components / custom scene proxy | −200 to −400 draws; better batching | L | Medium |
| 10 | Async chunk delta IO + preload mob assets/PSO | fewer load hitches | M | Low |
| 11 | Custom voxel collision (heightfield + hybrid) | Cook 10–50× cheaper; lower trace cost | XL | High |

Do not lower render distance, Lumen, or visual quality to reach these numbers; the wins above are
structural.

## 8. Proposed execution order

**Phase A — correctness (blocking):**
1. D1 StateTree: assign a tree or remove the component; mob test gate.
2. D2 release gate: wait for true load completion in PIE as well; separate the log.
3. D3 mesh publication: in-flight tracking, re-queue stale results, audit skip, completeness test.
4. D5 mob placement/controllers (land the drafted `PlaceMobOnFloor` and controller checks).
5. D6 degenerate triangle sanitization + mesher test.

**Phase B — load and streaming:**
6. Height-bounded loops (D7).
7. VOX-04a worker generation (CVar default 0 until parity + soak).
8. Bounded async collision cook with readiness gate (D4), or keep sync cook and target a
   collision representation with cheap cook.
9. Async chunk delta IO.

**Phase C — steady-state CPU/GPU:**
10. UI/Slate event-driven pass (target GT UI + Slate < 1.5 ms).
11. Per-frame trace/binding throttles; StateTree/Mass cleanup.
12. Shadow distance/chunk LOD; measure draw calls/GPU at 1080p.

**Acceptance criteria:**
- 15-minute soak at render distance 8: no fall-through, no missing meshes, no StateTree/Chaos
  errors, mobs move and never overlap geometry.
- Fixed route: p95 ≤ 12 ms, p99 ≤ 18 ms, no frame > 50 ms after warm-up.
- Menu → game load ≤ 4 s at 1080p with the loading screen covering the full ring.
- Steady state at 1080p: GPU ≤ 10 ms, GT ≤ 6 ms, draw calls ≤ 700.
- Packaged build input latency measured; no PIE-only conclusions.

## Appendix A — evidence

- `Saved/Profiling/CSV/Profile(20261212_042229).csv` — 8 s steady state without stat overlays.
- `Saved/Profiling/CSV/Profile(20261212_042043).csv` — 18.5 s with stat overlays (separates
  DebugHUD/Slate cost).
- `Saved/Profiling/VoxelBench-run-20261212-035429.csv` — fixed flying route, 4573 frames.
- `Saved/Logs/Lamplighter.log` — 28,684 lines; 97 Error, 988 Warning; StateTree, Chaos,
  mesh-repair and static-mesh counts in §5.
- `Saved/Patches/async-cook-experiment-2026-12-12.patch` — discarded experiment, not to merge
  as-is; useful reference for the bounded design.
- Focus verification: `GetForegroundWindow` returned `Lamplighter - Unreal Editor` for every
  capture.
