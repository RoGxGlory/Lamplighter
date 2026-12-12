# Phase B attempt — async collision cook crash (2026-12-12)

**Verdict:** REJECTED. The async collision-cook path crashed the editor during PIE. It has been
reverted; the stable Phase A build (`d5ed132`) is the current baseline.

## What was attempted

- Height-bounded meshing/generation loops.
- Worker terrain generation (`mdw.Voxel.AsyncGeneration 1`).
- Bounded async collision cooking (4 concurrent) with `OnComponentPhysicsStateChanged` as the
  completion signal, collision-ready gating for load/mobs, and deferred mesh publication while a
  cook was in flight.
- Guarded `UpdateMeshSection` against vertex-count changes.

## Crash

PIE crashed during the initial load, after the loading screen appeared:

```
Assertion failed: (Index >= 0) & (Index < ArrayNum)
Array index out of bounds: 7732 into an array of size 7732
```

Callstack (abridged):

```
UnrealEditor-Chaos.dll
UnrealEditor-Engine.dll
UnrealEditor-ProceduralMeshComponent.dll
AChunkActor::ApplyMeshData()            ChunkActor.cpp:1458
AChunkActor::ApplyMeshResult()          ChunkActor.cpp:379
AWorldGenerator::ProcessCompletedSnapshotMeshes()  WorldGenerator.cpp:1252
AWorldGenerator::ProcessGenerationQueue()
AWorldGenerator::Tick()
```

The failure is inside `UProceduralMeshComponent` while publishing/updating a section whose
collision cook is in flight. The exact engine-side invariant is not documented; the component's
async cook path and runtime section replacement do not tolerate this usage in UE 5.8.

A vertex-count guard and a “do not update while a cook is pending” guard were added after the
first crash, but the experiment was reverted before another full PIE run, so the guard is
**unvalidated**. It must not be presented as a fix.

## Revert and stable verification

- All Phase B source changes were reverted to `d5ed132` (Phase A).
- Patch preserved at `Saved/Patches/phase-b-async-cook-crash-2026-12-12.patch`.
- Build succeeded, **84/84** automation tests.
- Focused PIE on `d5ed132`:
  - loading screen shown, ring loaded, 197/197 chunks, 0 empty meshes;
  - three teleports (spawn → 3000/3000 → 9000/9000 → -3000/-3000), 214 chunks, 0 empty;
  - **>2 minutes** with the editor foreground: process alive, player walking at
    `(-3000,-3000,7898)`, **0 Error**, **0 Chaos degenerate**, **0 StateTree** lines.

## Decision

Do **not** use `UProceduralMeshComponent` async collision cooking with runtime section
replacement. The next safe options are:

1. Keep synchronous collision cooking (current stable behavior, ~9.7 s load).
2. Build a dedicated voxel collision representation (per-chunk heightfield / simple boxes /
   custom trimesh with controlled rebuild), then cook that instead of the render mesh.
3. Only after that, re-evaluate async generation independently from collision.

The height-bounded loops and worker generation can be re-landed separately with a focused PIE
soak; they were not the crash site but were reverted with the experiment to restore a known-good
build.
