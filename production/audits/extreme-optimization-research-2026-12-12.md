# Extreme optimization research — reaching Alpha-class budgets (2026-12-12)

**Question:** can Lamplighter run on the machines that ran Minecraft Alpha (2010), and how far can
the current UE 5.8 build be optimized?

**Verdict:** **Literal 2010 minimum hardware is impossible with UE 5.8.** Minecraft Alpha ran on
OpenGL 1.2–2.1 / DirectX 9–10 class GPUs (GeForce 8500 GT, Intel GMA 950); UE 5.8 requires a
DirectX 11 Feature Level 11 / Shader Model 5 GPU. Two product tracks are therefore needed:

1. **UE 5 classic tier** — keep UE 5.8, add an explicit low-spec renderer/simulation path. Realistic
   target: 2012+ DX11 low-end (Intel HD 4000 / GTX 480 class) at 720p, 30–60 FPS, with
   Alpha-class scene budgets.
2. **Separate classic client** — a lightweight engine (C++/OpenGL 3.3 or Godot 3 GLES2) sharing the
   voxel data formats, only if 2010 minimum hardware is a hard product requirement. This is a new
   client, not an optimization of UE 5.

The current build is far from both: 1072 draw calls, 4.76 M primitives, 7.5 ms GPU, 7.5 ms game
thread, 9.7 s load. This document lists what consumes that budget and which changes actually move
it, with estimated gains and risks.

## 1. What the Alpha-era target really was

| Source | CPU | RAM | GPU / API |
|---|---|---|---|
| MobyGames test machine (2010) | Core 2 Duo E6300 1.86 GHz | 3 GB | GeForce 8500 GT 512 MB |
| Alpha forum guidance | single/dual-core ~1.6–2.6 GHz | 2 GB | OpenGL 2.0, 128 MB+ |
| Mojang archive (later minimum) | Pentium 4 / Athlon 64 2.6 GHz | 2 GB | Intel GMA 950, OpenGL 1.2+ |

Alpha world format: **16×16×128 chunks**, split into **16×16×16 sections** for rendering; default
render distance around 8 chunks (Far was 12 before 1.7). Rendering was Java + OpenGL display lists,
simple textures, sky/block light, no dynamic GI, no shadows, no post-processing, no Lumen.

Reference points:
- Alpha level format: 16×128×16 chunks, sectioned.
- Minecraft performance analysis (2011): 16×16×128 chunks, 16³ sections rendered separately.
- Modern Sodium shows what the same scene can do when the renderer is data-oriented: multithreaded
  meshing, graph-based occlusion culling, compact ~20-byte vertices (−37.5 % bandwidth), visibility
  traversal before queuing geometry.

## 2. Why UE 5.8 cannot run on the 2010 minimum

- UE 5 requires **DirectX 11 Feature Level 11_0 / Shader Model 5** on Windows. The 2010 minimum
  GPUs (GeForce 8500 GT, GMA 950) are DX10/SM4 or OpenGL 2.x; they cannot create the RHI.
- Lumen software GI can run on DX11 SM5, but hardware ray tracing, Nanite, virtual shadow maps and
  MegaLights need DX12/SM6. The project currently enables Lumen, hardware ray tracing, Substrate,
  MegaLights and mesh distance fields; the mandatory-Lumen ADR (ADR-0001) conflicts with any
  2010-class target.
- UE 5.8 recommended specs are Windows 11, 32 GB RAM, DX12 GPU, 8 GB VRAM. The engine base cost
  alone is far above a 2010 dual-core with 2–3 GB.
- Even a UE 5 “classic” tier leaves the engine's base CPU/render-thread overhead. It can target
  2012+ low-end hardware, not the 2010 minimum.

## 3. Current budget vs Alpha-class target

| Metric | Current (720p-class PIE) | Alpha-class target (720p/60) | Gap |
|---|---:|---:|---:|
| Draw calls | 1072 | ≤ 100–200 | 5–10× |
| Shadow draw calls | 593 | 0–50 (or baked) | 10×+ |
| Primitives | 4.76 M | ≤ 0.5–1 M | 5–10× |
| GPU | 7.55 ms | ≤ 2–3 ms | 2.5–3.5× |
| Game thread | 7.48 ms | ≤ 2–3 ms | 2.5–3.5× |
| UI + Slate | 4.06 ms | ≤ 0.5 ms | 8× |
| Initial load | 9.7 s | ≤ 1–2 s | 5–10× |
| Transient graphics memory | 895 MB | ≤ 200–300 MB | 3–4× |
| Vertex payload (estimate) | ~76 B/vertex, ~700 MB | 16–24 B/vertex, ≤ 200 MB | 3–4× |

The current vertex format (`FVector` position/normal, two `FVector2D` UVs, `FLinearColor`,
`FProcMeshTangent`) is ~76 bytes per vertex. At ~4.76 M triangles (≈9.5 M vertices), that is roughly
700 MB of vertex data — consistent with the 895 MB transient allocation. This is the single largest
memory/bandwidth lever.

## 4. Optimization catalog

### 4.1 Geometry and rendering

| Change | Expected gain | Effort | Risk | Notes |
|---|---|---|---|---|
| Greedy / binary greedy meshing | **2–5× fewer triangles**, 10–30× faster meshing | L | Medium | Merge coplanar faces per section; sources report 5.3× cross-chunk and ~30× meshing speed. |
| Packed vertex format | **3–4× less vertex memory/bandwidth** | M | Medium | 16–24 B: 16-bit local position, packed normal/AO, slice index; Sodium uses ~20 B. |
| Replace `ProceduralMeshComponent` with RealtimeMeshComponent (MIT, UE 5.5–5.8) | 20–40 % less mesh CPU/memory, threaded streams, LODs | M | Medium | Vendor: faster and more memory-efficient than PMC; still needs custom collision. |
| Custom chunk scene proxy / one draw per chunk | **Target ≤ 200 draws**, remove 2 components/chunk | L/XL | High | Fits ADR-0013; avoids 197 actors + 394 components. |
| 16×16×16 sections | Per-section culling/remesh, Alpha-style; vertical culling | L | Medium | More draws unless batched; enables LOD and cheaper edits. |
| Chunk LOD (2×/4× merged far chunks, no caves/ores) | 2–4× fewer far triangles | L | Medium | Alpha had short view distance instead; LOD preserves distance at lower cost. |
| Hi-Z / graph occlusion culling | 20–60 % fewer visible chunks | L/XL | High | Sodium-style visibility graph or GPU Hi-Z. |
| GPU-driven indirect draws + GPU culling | 1–10 draws for all chunks | XL | Very high | Custom RHI/vertex factory work; the “infinite” end state. |
| Disable chunk dynamic shadows / shadow distance | **−500 draw calls**, −1–2 ms GPU | S/M | Visual | Alpha had no dynamic shadows; vertex AO + sun. |
| Forward renderer, no Lumen/RT/Substrate/MegaLights | **GPU 7.5 → ~2–3 ms** at 720p | M | ADR conflict | Needs a Classic quality tier/ADR exception; visual identity changes. |
| Simple unlit/lambert material, no PBR/DF/SSR/TSR | −1–2 ms GPU, less memory | S/M | Low | Texture array + vertex AO + fog; FXAA instead of TSR. |
| Resolution scale / 720p tier | 2× GPU at 720p vs 1440p | S | Product | Alpha-era target is 720p; not a substitute for structural work. |

### 4.2 Collision

| Change | Expected gain | Effort | Risk | Notes |
|---|---|---|---|---|
| **Custom voxel AABB collision** (player/mobs) | Remove 197 trimesh cooks; load 9.7 → ~1–2 s; no async-cook crash | XL | High | Minecraft used swept AABB; no physics engine for terrain. The only way to fully remove the PMC/Chaos risk. |
| Heightfield + hybrid boxes | 10–50× cheaper cook than trimesh; caves/overhangs need boxes/trimesh | L/XL | Medium | Heightfields are the standard recommendation for terrain; cannot represent caves alone. |
| Greedy box collision per chunk | Much simpler than trimesh; cheap cook | L | Medium | Merge solid voxel runs into boxes; good for cubes, approximate for details. |
| Keep sync cook, no async | Stable current behavior | S | None | 9.7 s load remains; no crashes. |

**Do not** retry async collision cooking on `UProceduralMeshComponent`; it crashed with a Chaos
array OOB (`production/evidence/phase-b-async-cook-crash-2026-12-12.md`).

### 4.3 Data, storage and streaming

| Change | Expected gain | Effort | Risk | Notes |
|---|---|---|---|---|
| Height-bounded loops (mesh/snapshot/light) | 30–50 % less CPU in those passes | S/M | Low | Terrain averages 76.6 blocks vs 192 storage. Safe first slice. |
| Worker terrain generation (VOX-04a, already drafted) | Generation p95 6 → <1 ms | M | Medium | Parity + PIE soak required; independent from collision. |
| Paletted/bit-packed chunk storage | 4–16× less block memory | L | Medium | ADR-0011; 49 KB/chunk raw → a few KB. |
| 128-height classic tier | 33 % less vertical work/memory | M | Design | Terrain is 73–82; 128 is enough for current content. |
| Chunk pooling / no actor per chunk | −0.5–1 ms GT, less memory/GC | L | High | Custom chunk manager + scene proxies. |
| Async chunk delta IO | Fewer load/unload hitches | M | Medium | Off-thread read/write with revision checks. |
| Load budget/priorities/cancellation | Predictable load, no starvation | M | Medium | UE::Tasks, distance priority, cancellation. |
| Preload mob assets/PSO | Remove spawn/load hitches | S | Low | EyeElemental static meshes loaded on demand today. |

### 4.4 CPU, UI and AI

| Change | Expected gain | Effort | Risk | Notes |
|---|---|---|---|---|
| Event-driven UI, no per-frame invalidations | **UI+Slate 4.06 → ≤ 1.5 ms** | M | Low | Confirmed per-frame `SetRenderOpacity`/`SetBrushColor`; cache and update on change. |
| Remove per-frame traces/binding scans | −0.2–0.4 ms | S | Low | Highlight/melee target at 10–20 Hz; bind once. |
| StateTree/Mass cleanup | −0.9 ms + no log spam | S | Low | Phase A removed StateTree errors; Mass still ticks ~0.9 ms and appears unused. |
| Mob LODs/animation budgets | GPU/CPU headroom with many mobs | M | Low | PERF-02; impostors at distance. |
| MassEntity for crowds | 100s of mobs at low cost | L | Medium | Only if crowd scale is a design goal. |

### 4.5 Content and memory

- Texture arrays are already used; keep 16-bit/compressed slices, avoid per-block materials.
- Remove/avoid PBR, Substrate, distance fields, virtual textures and TSR in the classic tier.
- Use vertex AO/light instead of dynamic GI; bake what does not move.
- Compress meshes (packed vertices), pool mesh buffers, cap transient memory.
- Mob meshes: LODs/impostors, no per-mob dynamic shadows at distance.

## 5. Two realistic trajectories

### Track A — UE 5 classic tier (recommended first)

**Target:** 2012+ DX11 low-end (Intel HD 4000/GTX 480 class), 720p, 30–60 FPS, 8 chunks.
**Required:** forward renderer; Lumen/RT/Substrate/MegaLights off in this tier; no dynamic chunk
shadows beyond a short distance; greedy meshing + packed vertices + RealtimeMesh/custom proxy;
custom voxel collision or heightfield; 128 height; worker generation; UI/Slate event-driven.
**Effort:** months, incremental; no new engine.
**Risk:** the Lumen-mandatory ADR must be amended for the classic tier; visual identity differs.
**Expected:** GPU ~2–3 ms, GT ~2–3 ms, ≤200 draws, ≤1 M triangles, load ~2 s on modern hardware;
on 2012 low-end likely 30–60 FPS at 720p.

### Track B — separate classic client (only if 2010 minimum is mandatory)

**Target:** GeForce 8500 GT / GMA 950 class, 2–3 GB RAM, 720p.
**Required:** OpenGL 2.1/3.3 renderer (C++/raylib or Godot 3 GLES2), 16×16×128 chunks, 16³
sections, display lists/VBOs, simple textures, flood-fill lighting, AABB collision, chunk streaming.
**Effort:** a second client, shared data formats and simulation core; very large.
**Risk:** scope, duplicated content/UI, two codebases.
**Verdict:** UE 5 cannot be optimized into this tier. If the requirement is literal, budget a
separate client; otherwise define the minimum as 2012+ DX11 and use Track A.

## 6. Prototype plan (each spike must pass a focused PIE gate)

1. **P1 — RealtimeMesh + packed vertices + one section per 16³** on a fixed 8-chunk scene.
   Pass: ≤200 draws, ≥30 % less mesh memory, no PIE crash.
2. **P2 — Greedy meshing** on the same scene. Pass: ≥2× fewer triangles, meshing ≤ current time.
3. **P3 — Custom voxel AABB collision** (player + mobs) on a test map. Pass: 0 fall-through,
   load ≤ 2 s, no Chaos trimesh cooks, mobs move/spawn correctly.
4. **P4 — Classic renderer tier** (forward, Lumen off, no RT/Substrate/MegaLights, simple
   materials/shadows). Pass: GPU ≤ 3 ms at 720p, visually coherent; ADR approved.
5. **P5 — Data-oriented chunk manager/custom proxy** (no actor/component per chunk).
   Pass: GT ≤ 3 ms, 0 per-chunk UObject churn, stable streaming.
6. **P6 — Worker generation + async delta IO**. Pass: load ≤ 2 s; no stale/hole/mob issues.
7. **P7 — Track B feasibility** (Godot 3/C++ prototype with the same chunk format) only if the
   literal 2010 target is confirmed.

## 7. Immediate next actions

1. Re-land **height-bounded loops** alone (no collision/async changes), with a 2-minute focused PIE
   soak, then commit. Expected low-risk CPU/memory win.
2. Re-land **worker terrain generation** behind its CVar, validate parity + PIE, then decide default.
3. Prototype **custom voxel collision** before any further collision work; it removes the crash class
   and is the main load-time unlock.
4. Add the **classic tier** ADR (Lumen exception) and prototype P4 only after the collision path is
   safe.
5. Keep async collision cooking disabled on `ProceduralMeshComponent`.

## 8. References

- Minecraft Alpha level format (16×128×16 chunks): https://minecraft.wiki/w/Java_Edition_Alpha_level_format
- Minecraft performance analysis, 16³ sections/display lists: https://optifog.blogspot.com/2011/08/understanding-minecraft-performance.html
- Alpha hardware (MobyGames test machine): https://www.mobygames.com/game/48604/minecraft/
- Alpha hardware guidance (OpenGL 2.0, 128 MB): https://www.minecraftforum.net/forums/archive/alpha/alpha-survival-single-player/820794-hardware-requirements-for-alpha-only
- Mojang archived minimum (GMA 950/OpenGL): https://web.archive.org/web/20130819173020/help.mojang.com/customer/portal/articles/325948-minecraft-system-requirements
- UE 5 hardware specifications: https://dev.epicgames.com/documentation/unreal-engine/hardware-and-software-specifications-for-unreal-engine
- UE 5 DX11/SM5 minimum and Lumen software RT: https://forums.unrealengine.com/t/does-lumen-work-with-dx11/612234
- RealtimeMeshComponent (MIT, UE 5.5–5.8): https://triaxis.games/realtime-mesh/ and https://github.com/TriAxis-Games/RealtimeMeshComponent
- Binary greedy meshing: https://github.com/cgerikj/binary-greedy-meshing
- Cross-chunk greedy meshing 5.3× fewer triangles: https://github.com/DanielWLiu07/voxel-engine
- Sodium optimization (20-byte vertex, occlusion, threaded meshing): https://sodiumminecraft.com/features.html and https://minecraftnerds.com/optimization/sodium-lithium-ferritecore-benchmarks
- Teardown voxel renderer (OpenGL 3.3, voxel ray tracing): https://juandiegomontoya.github.io/teardown_breakdown.html
- Godot 4 Compatibility (OpenGL 3.3) vs Godot 3 GLES2: https://docs.godotengine.org/en/stable/tutorials/rendering/renderers.html and https://docs.godotengine.org/en/stable/tutorials/migrating/upgrading_to_godot_4.html
- Heightfield vs trimesh terrain collision: https://forums.developer.nvidia.com/t/terrain-triangle-mesh-vs-heightfield/36804
- Custom voxel AABB collision: https://gamedev.stackexchange.com/questions/139106/voxel-blocks-world-physic
- UE 5 forward shading trade-offs: https://forums.unrealengine.com/t/forward-shading-strange-test-result/2266480
- Nanite GPU-driven geometry (target end state): https://dev.epicgames.com/documentation/unreal-engine/nanite-virtualized-geometry-in-unreal-engine
