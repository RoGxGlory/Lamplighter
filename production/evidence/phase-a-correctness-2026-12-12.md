# Phase A — spawn/loading/mob correctness hardening (2026-12-12)

**Verdict:** PASS. The P0 defects from the performance/defect audit are fixed in the stable
spawn-safety build. Build succeeds, 84/84 automation tests pass, and focused PIE shows a clean
loading gate, complete chunks, zero StateTree/Chaos/mesh-repair errors, and moving mobs.

**Build:** `1bf4654` + this slice. **Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, PIE,
editor focused with the window-handle + `AttachThreadInput` procedure.

## Fixes

### 1. Mob StateTree no longer errors (D1)

`AMobAIController` no longer creates `UStateTreeAIComponent`. No tree was assigned, so every
controlled mob produced “State Tree asset is not set”, “Could not find context actor of type Pawn”
and Start/StopLogic warnings. The native goal scheduler in `AMobCharacter` is authoritative and
keeps moving/chasing. Regression test:
`Lamplighter.Mobs.ControllerHasNoUnconfiguredStateTree` asserts the controller CDO has no
StateTree component.

### 2. Real loading gate in every load path (D2)

- `ULoadingScreenManager::BeginWorldLoad()` is called by `AWorldGenerator::BeginPlay`; PIE/direct
  map starts now show the same loading screen as menu travel.
- `ReleasePlayerAfterLoad` no longer treats “no loading screen” as “ring loaded”. It waits for
  `IsWorldLoadComplete()` or a 20 s timeout; the “render ring loaded” log only prints on a true
  completion.
- In PIE the ring generation now keeps the 12 ms loading budget and stays frozen until the ring
  is complete.

Evidence (log):

```
LoadingScreenManager: BeginWorldLoad
WorldGenerator: spawn ready; player at (200,200,7898)
WorldGenerator: render ring loaded; player released.
LoadingScreenManager: world ready, loading screen hidden.
```

Load: ~9.7 s focused. The screen was captured during the load
(`phaseA-loading-screen.png`).

### 3. Mesh publication completeness (D3)

- `AuditActiveChunks` now skips chunks with a worker mesh in flight
  (`PendingSnapshotMeshes`, `PendingAsyncMeshes`), removing the 87 false “has no mesh; rebuilding”
  repairs seen in the audit.
- A malformed/expired mesh job now triggers a synchronous `UpdateMesh()` instead of dropping the
  chunk invisibly; a revision-mismatched result already did this.
- `GetPendingMeshPublicationCount()` added for diagnostics.

### 4. Mob placement and controllers (D5)

- `PlaceMobOnFloor` traces the floor, sets the capsule exactly above the hit, then steps up one
  block at a time until the capsule no longer overlaps `ECC_Pawn` geometry. The spawn is aborted
  if no safe spot exists. Used by both spawn paths.
- `EnsureMobControllers` scans the world every 2 s and gives every non-custom mob without a
  controller an AI controller. This fixes level-placed/POI-restored mobs that bypassed the
  spawner. Mobs still use the native 10 Hz wander/chase loop and move.

### 5. Degenerate collision triangles (D6)

- `SanitizeMeshTriangles` removes zero-area triangles from both mesh buffers before
  `CreateMeshSection_LinearColor`; a warning reports how many were removed per chunk.
- New test `Lamplighter.Voxel.NoDegenerateTriangles` generates solid/non-solid meshes with stone,
  grass, sand, glass, leaves, water and torches through both the legacy mesher and the snapshot
  mesher, and fails if any triangle area is zero.
- Focused PIE session: **0** “Degenerate triangle” Chaos warnings, **0** removals (the runtime
  meshes in this session were clean; the sanitizer is the safety net).

## PIE evidence

| Check | Result |
|---|---|
| Loading screen in PIE direct | shown, full ring wait |
| Player after load | `(200, 200, 7898)`, walking, not falling |
| Chunks | **197/197**, 0 empty mesh sections |
| StateTree errors | **0** |
| Chaos degenerate warnings | **0** |
| “has no mesh” repairs | **0** |
| Mobs | 41 alive, **0 unpossessed** non-custom, **0 below the world** |
| Mob movement | positions change between samples (e.g. Creeper_C_0 `(-2938,-19)` → `(-2918,-4)`, RockElemental_C_3 `(-32,-2726)` → `(-14,-2709)`) |
| Void drop | player placed at `z=-5000`, rescued to `(200,200,7898)`, walking |
| Respawn | `Kill()` → `(200,200,7898)`, HP 20, walking |
| Tests | **84/84** |

Screenshots: `phaseA-loading-screen.png`, `phaseA-loaded-world.png`.

## Limitations / next

- Initial load is still ~9.7 s because collision cooks synchronously on the Game Thread. The
  bounded async-cook design from the audit (Phase B) is the next load/perf target.
- The StateTree asset `/Game/AI/ST_Mob_Behavior` exists and compiles, but is not assigned. If the
  project returns to StateTree-driven behavior, assign it and re-enable the component with a
  proper context; do not recreate an unconfigured one.
- Phase B: height-bounded loops, worker generation, safe async collision cooking, async chunk
  delta IO. Phase C: UI/Slate, traces, shadows/LOD.
