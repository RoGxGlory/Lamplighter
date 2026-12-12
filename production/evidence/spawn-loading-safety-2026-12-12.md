# Spawn, loading screen and chunk completeness (2026-12-12)

**Verdict:** PASS. The player now spawns and respawns on collision-ready ground, a real loading
screen covers menu → game travel until the whole render ring is generated and meshed, and a
watchdog repairs any chunk that ends up without data or without a mesh.

**Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, EngineWire MCP, PIE in the editor.

## Incidents fixed

1. **Fall through the world at spawn.** The async mesh path published chunk meshes a few frames
   after generation; the player was unfrozen and fell before collision existed. The loading
   screen was also removed at `PostLoadMap`, long before terrain generation.
2. **Holes in the world.** The snapshot mesh publisher applied at most one result per frame and
   dropped a rejected result without retrying; at 20–30 FPS a 197-chunk ring took >6 s and any
   dropped result stayed invisible.
3. **Fall through during respawn.** `UPlayerVitalSystem::HandleRespawnTimer` teleported to
   `(predicted height + 2) * BlockScale` without a collision trace, unconditionally.

## Fixes

- **Spawn gate**: the pawn is frozen (no input, no gravity) before terrain work. The 5×5 spawn
  area is generated with immediate synchronous collision. The pawn is then placed by tracing
  down onto `ECC_WorldStatic`, adding the capsule half-height and stepping up one block at a time
  until the capsule no longer overlaps geometry. Input stays locked until the ring is ready.
- **Loading screen handshake**: `ULoadingScreenManager` keeps the widget visible after
  `PostLoadMap` (and re-adds it to the new viewport), then polls
  `AWorldGenerator::IsWorldLoadComplete()`: spawn ready, all queues empty, all active chunks have
  generated data and at least one mesh section, and the expected render-distance chunk count is
  present. Minimum display 1.5 s; timeout 30 s.
- **Mesh completeness**: the snapshot publisher no longer caps at one result per frame; a
  revision-mismatched result triggers an immediate synchronous rebuild instead of being dropped.
- **Chunk audit**: every 2 s, active chunks not pending generation are checked. Missing data is
  regenerated; a missing mesh is rebuilt synchronously. This is a safety net for any future
  publication gap.
- **Collision**: asynchronous collision cooking was **removed**; every chunk cooks on the Game
  Thread with its mesh. Async cooking could leave a collision gap that a moving mob or pawn fell
  through.
- **Rescue**: a pawn below the lowest cave layer (`Z < 5 * BlockScale`) is regenerated and placed
  back on the surface. Mobs below that layer are removed rather than falling forever.
- **Respawn**: `HandleRespawnTimer` asks the generator to generate the death column and place the
  pawn safely; if it cannot, the death screen stays up and the attempt retries every 0.5 s.
- **Mobs**: spawning is gated on `IsWorldLoadComplete()`; each spawn additionally requires a real
  floor trace, and mobs without one are destroyed instead of spawned.

## PIE evidence

### Menu → game loading screen

Log (`LogTemp` / `LogWorldGenerator`):

```
[40.711] LoadingScreenManager: PreLoadMap /Game/FirstPerson/Lvl_FirstPersonTest
[41.798] LoadingScreenManager: PostLoadMap
[50.504] WorldGenerator: render ring loaded; player released.
[50.515] LoadingScreenManager: world ready, loading screen hidden.
```

Screen visible for ~8.7 s, covering the full ring generation. The loading widget was captured on
screen during the transition (`loading_screen_menu_flow.png`).

### Final state after the screen

| Check | Result |
|---|---|
| `IsWorldSpawnReady` / `IsWorldLoadComplete` | true / true |
| Player | `(200, 200, 7898)`, walking, not falling |
| Active chunks / chunk actors | 197 / 197 |
| Chunks with zero mesh sections | **0** |
| Pending generation | 0 |

### Saved position inside rock

Saved with `SaveWorld()` at `(200, 200, 1000)` (inside the terrain, height 77). After PIE
restart: player restored to `(200, 200, 7898)`, standing on the surface.

### Void fall

Walking drop from `(-3000, -3000, 9000)`: the pawn reached the bedrock layer, the rescue fired,
and the player ended at `(-3000, -3000, 7898)` on terrain height 76, walking.

### Respawn

`Kill()` at `(-3000, -3000, 7898)`: after the respawn delay the player reappeared at
`(-3000, -3000, 7898)`, HP 20, walking, not falling.

### Mobs

After load: 28 mobs, **0 below the world, 0 falling**, lowest Z 7492 over terrain around 7500.

## Benchmark (fixed flying route)

4573 frames in 43.5 s: avg 9.51 ms, p50 8.33, p95 17.32, p99 26.03, max 90.13; >16.7 ms 5.3 %,
>33.3 ms 0.1 %. The p95 cost comes from returning collision cooking to the Game Thread; the
previous 10.17/14.90 ms run used async cooking, which is unsafe. A future safe async cook must
gate mob/pawn movement on collision completion (VOX-04c / PERF-01).

## Limitations

- First load costs ~8.7 s at render distance 8 because collision cooking is synchronous; this is
  hidden by the loading screen but is the next performance target.
- Respawn retries every 0.5 s if the death column cannot be generated; the death screen stays up.
- Automated tests: build succeeded, **82/82** automation tests pass.
