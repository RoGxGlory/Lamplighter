# Minecraft Reference Porting Plan

Status: **Active**
Created: 2026-12-07
Last verified: 2026-12-12 (65/65 automation tests)
Reference catalog: `Docs/MINECRAFT_REFERENCE_MAP.md`

## Objective

Use Minecraft 26.3 as the production-proven technical and behavioral reference for applicable
Lamplighter systems, then upgrade those systems for UE 5.8, native C++ data locality,
deterministic multicore computation, and the project's horror-survival design.

This is a migration plan, not a parity checklist. Each work package must preserve project GDD
decisions and explicitly record where Lamplighter diverges.

## Definition of a Completed Port

A system is not considered ported merely because it behaves similarly in a happy-path demo. It
must have:

1. A documented list of inspected Minecraft source files.
2. Extracted invariants and edge cases.
3. An approved GDD or explicit statement that behavior follows the reference.
4. An ADR for architecture or ownership changes.
5. Plain-data schemas with stable identifiers.
6. Clear Game Thread and worker ownership.
7. Determinism, invariant, edge-case, and cancellation tests where applicable.
8. Unreal Insights/VoxelBench evidence against an agreed budget.
9. Updated implementation documentation and registries.

## Workstream 0: Baselines and Guardrails

### Deliverables

- Keep `minecraft_src/` local and ignored.
- Maintain `Docs/MINECRAFT_REFERENCE_MAP.md` as new systems are inspected.
- Add fixed-seed test worlds and scripted scenarios.
- Record baseline Game Thread, worker, memory, Actor, tick, timer, AI, spawn, path, and save costs.
- Add static/code-review checks preventing worker lambdas from capturing `UObject` pointers.

### Exit criteria

- Every following workstream has measurable before/after data.
- No performance claim relies only on FPS.

## Workstream 1: Stable Runtime Data

### Reference

- Registries, block states, item stacks, tags, recipes, attributes.

### Deliverables

- Stable `FBlockStateId`, `FBlockId`, `FItemId`, `FMobTypeId`, and registry versioning.
- Dense immutable runtime tables for hot properties.
- Compiled tags for block, item, tool, spawn, collision, lighting, and loot categories.
- Remove block IDs as item proxies.
- Migration path from current `uint8` IDs and sparse metadata.

### Dependencies

- Save schema and content registries.

### Exit criteria

- Unknown/duplicate IDs fail validation.
- Hot loops contain no DataTable scans or string comparisons.
- Save/load tests preserve IDs across restarts and content reorderings.

## Workstream 2: Deterministic Simulation Foundation

### Reference

- `MinecraftServer`, `ServerLevel`, `LevelTicks`, `DistanceManager`.

### Deliverables

- ADR-0020 fixed-step subsystem.
- Explicit phase order and domain scheduler.
- Chunk-scoped scheduled work with stable ordering and budgets.
- Ticket-driven loaded, visible, block-ticking, entity-ticking, and collision-active states.
- Snapshot versioning, command buffers, cancellation generations, and telemetry.

### Migration order

- [x] 1. Instrument current ticks/timers.
- [x] 2. Introduce clock and scheduler in shadow mode.
- [x] 3. Implement day/night and vitals scheduler cadence behind runtime rollback CVars.
  Default remains legacy until authoritative state equivalence is automated.
- [ ] 4. Move spawner cadence.
- [ ] 5. Move mob sensor/decision cadence.
- [ ] 6. Remove replaced timers only after behavior-equivalence tests pass.

### Package 1 evidence (2026-12-07)

- `LamplighterEditor` build succeeded on UE 5.8.2 (CL 56702186).
- Seven `Lamplighter.Simulation.*` tests passed, including cadence rollback policy.
- Full `Lamplighter.*` run: **22/22 passed** at the time (2026-12-07). The wind-persistence test was corrected to
  create a real `UGameInstance` through `FTestWorldWrapper`, preserving
  `UGameSettingsSubsystem` as the single writer.
- Shadow expected cadence is synthetic and aggregated per path. It is not yet proof of
  per-instance equivalence, and no gameplay timer has been removed.
- Fixed 120 s stationary baseline recorded:
  `Docs/architecture/simulation-reference-baseline-2026-12-07.md`. Effective cadence after
  startup was 19.98 Hz, frame p95 was 6.599 ms, and no shadow work was deferred or coalesced.
- Day/night and vitals migration implemented behind `mdw.Sim.MigrateAll`,
  `mdw.Sim.MigrateDayNight`, and `mdw.Sim.MigrateVitals` rollback CVars.
- Migrated 120 s comparison on the same build: `DayNight 1191/1191 dispatched/0 legacy`,
  `Vitals 476/476/0 legacy`, frame p95 7.802 ms versus 7.837 ms legacy.
- Not yet proven: per-instance authoritative state equivalence. Default migration remains off.

### Exit criteria

- Identical results across frame rates and worker counts.
- Inactive chunks produce no simulation work.
- Gameplay simulation remains under 4 ms on the reference scenario.

## Workstream 3: Voxel World Pipeline

### Reference

- Paletted sections, heightmaps, chunk statuses, generation tasks, light engine, section compiler.

### Deliverables

- Complete ADR-0011 migration.
- Versioned paletted section persistence.
- Async worldgen, light, meshing, collision preparation, and upload budgets.
- Incremental sky/block light and scheduled block updates.

### Exit criteria

- Defined by ADR-0011 and `design/gdd/voxel-chunk-pipeline.md`.

## Workstream 4: Entity Records and Activation

### v1 implemented (2026-12-08)

- Stable `uint64 EntityId`, versioned `FEntityRecord`, and `UEntityRecordSubsystem`.
- `Actor <-> Record` activation at the `EntityTicking` boundary; deferred activation preserves
  type/health.
- Versioned `Entities.dat` save/load and record merge on load.
- `bPersistent` captured/restored; soft despawn (32 blocks / 30 s + entity jitter) added under
  ADR-0025.
- Still deferred: section spatial index, AI memory/inventory/effects in records, "moved while
  away" simulation, async/atomic record I/O, non-mob records.

### Reference

- Entity lifecycle, persistent entity sections, mob persistence/despawn, simulation tickets.

### Deliverables

- Stable `FEntityId` and versioned `FEntityRecord`.
- Explicit active Actor versus inactive record states.
- Activation/deactivation preserving health, memory, inventory, target intent, and position.
- Persistence-required and natural-despawn policies.
- Spatial index by chunk/section.

### Exit criteria

- Distant entities own no Actor or per-entity timer.
- Activation round-trips without state loss.
- Entity counts and caps remain correct through unload/reload.

## Workstream 5: Spawn and Ecology

### v1 implemented (2026-12-07)

- `design/gdd/natural-spawning.md` defines caps, solo distribution, placement, RNG, and tuning.
- Deterministic cycle RNG: world seed + simulation tick + cycle + player index.
- Loaded-column surface scan with predicted-height validation (±24 blocks) and a real
  `ECC_WorldStatic` floor trace; no spawn on collision that is not built.
- Global, category, and per-player local caps; weighted types; solo distribution (group size 1).
- Runtime AI controller + `bRunPhysicsWithNoController` so spawned mobs wander, chase, and take
  physical knockback.
- Night smoke test: filled the 20-mob cap in 30 s with all four hostile types and valid fallbacks.
- Soft despawn/persistence implemented 2026-12-08 (32 blocks / 30 s + entity jitter; persistent
  POI/boss/Angel records).
- Still deferred: biome/structure tables, name-tag persistence exceptions, multi-player local
  caps, cached heightmap/light queries, and Angel-specific ecology.

### Reference

- `NaturalSpawner`, `LocalMobCapCalculator`, `SpawnPlacements`, biome spawn settings.

### Deliverables

- Category caps scaled by eligible simulation chunks.
- Per-player local caps.
- Data-driven placement, biome/POI/structure, light, and surface predicates.
- Group/cluster spawning and deterministic RNG streams.
- Worker candidate generation over snapshots; final Game Thread validation.
- Soft/hard despawn and persistence exclusions.

### Project-specific extension

- Darkness, powered light infrastructure, weather, Angel density, and horror POIs modify spawn
  tables through explicit GDD rules rather than ad hoc multipliers.

### Exit criteria

- Same seed/input produces identical spawn event logs.
- No spawn occurs in unloaded, collision-invalid, over-cap, protected, or stale locations.
- Spawn candidate work respects its budget under worst-case darkness.

## Workstream 6: Navigation

### v1 implemented (2026-12-07)

- `design/gdd/mob-navigation.md` defines node rules, costs, bounds, and runtime integration.
- Pure bounded A* over an injected voxel query; no world access in the algorithm.
- Step-up 1, drop 3, diagonal corner cutting refused, partial path to closest reachable node.
- Chase repaths every 0.45 s or after a 2-block target move; stuck path clears after 0.8 s.
- Runtime budget: 256 visited nodes, path cost 96, radius 48.
- Six `Lamplighter.Navigation.*` tests pass.
- Still deferred: async worker jobs, path cache, spider climb evaluator, door/water traversal,
  wander pathing, and revision-aware snapshots.

### Reference

- `PathFinder`, `NodeEvaluator`, `WalkNodeEvaluator`, `PathNavigation`.

### Deliverables

- Immutable voxel navigation snapshots.
- Bounded asynchronous A* with terrain penalties and partial paths.
- Path cache, recompute throttle, revision rejection, stuck detection, and timeout.
- Capability profiles for humanoid, spider, Angel, and future NPC movement.
- Game Thread path following through Unreal movement components.

### Exit criteria

- Paths never traverse invalid clearance or unsupported floor.
- Block edits invalidate only affected path regions.
- Pathfinding remains bounded under unreachable targets and mass requests.

## Workstream 7: Mob Intelligence

### v1 implemented (2026-12-07)

- `design/gdd/mob-ai.md`: goal priorities, memory lifetime, sensor cadence, and edge cases.
- `FMobGoalScheduler`: highest-priority valid goal, tie stability, interruptible vs locked goals.
- `FMobMemoryBank`: expiring actor/location memories.
- `TickAIStateMachine` now builds candidates from memory and range instead of hard-coded
  transitions; existing Chase/Attack/Flee/Explode/Wander functions execute the selected goal.
- Perception refresh staggered per mob; default target memory 5 s.
- Five `Lamplighter.AI.*` tests pass; full suite **33/33** at the time (2026-12-07).
- Still deferred: shared sensor broadphase, typed multi-sensor rates, Brain activities/ schedules,
  last-seen pathing, StateTree task migration, and server-authoritative perception.

### Reference

- `GoalSelector`, `Brain`, memories, sensors, behaviors, activities.

### Deliverables

- Native prioritized goals with exclusive control flags.
- Typed expiring memory store.
- Staggered sensors publishing memories.
- Activity requirements and cleanup rules.
- StateTree integration as UE orchestration/content authoring, not replacement for core rules.
- Remove `TickAIStateMachine()` compatibility authority.

### Initial migration

1. Zombie: target acquisition, path, melee, sunlight response.
2. Skeleton: ranged spacing, line of sight, projectile prediction.
3. Spider: climbing capability and path evaluator.
4. Creeper: swell goal, fuse interruption, explosion command buffer.
5. Angels: observation/light memories and bespoke activities from the Angel GDD.

### Exit criteria

- Goals start, continue, interrupt, and stop deterministically.
- Sensor spikes are staggered.
- No AI decision scans all Actors directly.
- Twenty-plus active mobs remain within the agreed gameplay budget.

## Workstream 8: Combat, Attributes, Effects, Loot, and XP

### v1 implemented (2026-12-08)

- ADR-0023: shared `UCharacterAttributeSet` for the player and every enemy; GAS on
  `UPlayerVitalSystem` and `AMobCharacter`.
- Instant damage/healing effects with `Data.Damage` / `Data.Healing` SetByCaller tags.
- Periodic burning/poison effects; armor mitigation; move-speed attribute.
- Player melee on `IA_Break` with controller-priority Started+Ongoing consumption, mob retaliation,
  mutual knockback, spider poison, mob grounding, and timed death/respawn.
- Still deferred: typed damage context, one death pipeline, generic status effects/immunity,
  gameplay cues/hit feedback, loot tables, and attribute/effect persistence.

### Reference

- Attribute map, damage sources, effects, LivingEntity combat, loot tables, XP orbs.

### Deliverables

- Shared vitals/attribute model compatible with project GAS requirements.
- Typed damage context and one death pipeline.
- Data-driven loot with deterministic context.
- Batched explosion evaluation and block mutation.
- Correct death versus despawn distinction.

### Exit criteria

- Damage, modifiers, immunity, death, drops, and XP have deterministic tests.
- Loot never uses block proxy IDs.
- Explosions produce one coalesced voxel update/remesh transaction.

## Workstream 9: Items, Inventory, Containers, Crafting, and Furnaces

### Reference

- Item stacks/components, player inventory, container menus, recipes, furnace block entity.

### Deliverables

- Item registry and stack component model.
- Authoritative player/container inventories independent of UI.
- Validated slot transactions and change notifications.
- Indexed recipe registry and cached matching.
- Per-furnace persistent processing records scheduled centrally.
- View-model-only UI integration.

### Exit criteria

- Property-based tests prove item-count conservation.
- Crafting/furnace results are deterministic and consume exact inputs/fuel.
- UI can be recreated without losing or duplicating inventory state.

## Workstream 10: Persistence and I/O

### Reference

- Serializable chunk snapshots, region storage, I/O worker, saved data, data fixers.

### Deliverables

- Immutable save snapshot captured on the Game Thread.
- Worker encoding/compression and atomic file replacement.
- Versioned world, chunk, entity, inventory, scheduler, POI, and weather schemas.
- Dirty tracking, autosave budget, backups, and recovery reporting.
- Explicit migration or incompatibility policy per version.

### Exit criteria

- Forced shutdown/corruption tests retain the last valid save.
- No worker reads live mutable Actors or containers.
- Autosave causes no frame-budget violation in the reference world.

## Workstream 11: POIs, NPCs, and World Ecology

### Reference

- POI manager/sections, structure pools, Villager Brain, schedules, memories.

### Deliverables

- Section-local POI index and async spatial queries.
- Deterministic authored-POI placement integrated with chunk stages.
- Colonist schedules, jobs, observation staffing, and power dependencies driven by the project
  GDD.
- Persistent POI/NPC records and activation.

### Exit criteria

- POI queries do not scan Actors.
- Placement remains deterministic across generation order.
- Colonist activity survives activation and save/load.

## Priority and Dependencies

```text
0 Baselines
  -> 1 Stable IDs/registries
  -> 2 Simulation foundation
       -> 3 Voxel pipeline
       -> 4 Entity activation
            -> 5 Spawn
            -> 6 Navigation
                 -> 7 Mob intelligence
                      -> 8 Combat/loot
  -> 9 Items/inventory/recipes
  -> 10 Persistence (integrates continuously with 1-9)
  -> 11 POI/NPC ecology
```

Persistence schema design begins with Workstream 1 and is implemented incrementally; it is not
deferred until every gameplay system is complete.

## Immediate Next Package

Foundation packages completed by 2026-12-09:

- [x] Fixed-step clock, deterministic scheduler, telemetry, and cadence rollback CVars.
- [x] Chunk simulation domains and player tickets.
- [x] Entity records, activation, versioned persistence, soft despawn, and a chunk spatial index.
- [x] GAS stats/combat v1, mob movement/knockback, grounding, and solo spawn distribution.
- [x] Celestial Vault sky integration (ADR-0024).
- [x] World save v2: player/time/weather/quick slots, atomic `World.dat`, Continue, corruption fallback (ADR-0026).
- [x] Furnace slots, 8 s cook time, carry-over burn, and output-full pause (block proxies).
- [x] Region-grid chapel, chunk POI index, two-Angel nest, POI save section (ADR-0027).
- [x] Full automation suite: **65/65 Success**.

Next package: **Workstream 3, async voxel pipeline** — paletted section storage, heightmaps,
immutable snapshots, worker generation/light/meshing/collision, revision-validated publication, and
incremental light. This is the gate for 192-block height, large render distances, and cheaper
spawn/light queries.

Exit gate for the package:

1. No synchronous generation/remesh on the Game Thread in the reference scenario.
2. Stale worker results are rejected by revision.
3. Spawn and light queries use heightmaps/cached data rather than column scans.
4. Reference baseline shows no regression in p95/p99 frame time.
5. New tests cover snapshot publication, cancellation, and chunk-boundary seams.

No existing timer is removed until its replacement is tested and approved.
