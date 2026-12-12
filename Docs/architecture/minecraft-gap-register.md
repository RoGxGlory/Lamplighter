# Minecraft System Gap Register

Status: **Active**
Created: 2026-12-08
Reference catalog: `Docs/MINECRAFT_REFERENCE_MAP.md`
Porting plan: `Docs/architecture/minecraft-reference-porting-plan.md`
Simulation ADR: `Docs/architecture/adr-0020-deterministic-multicore-simulation.md`

## Purpose

This register records what is actually implemented, what is partial, and what is missing relative
to the systems inspected under `minecraft_src/`. It is a dependency-ordered implementation list,
not a feature-parity checklist. Minecraft behavior is retained where it is production-proven and
compatible with LAMPLIGHTER; it is not copied literally.

## Current Baseline

Implemented and verified:

- Fixed-step simulation clock and deterministic scheduler in shadow mode.
- Day/night and player-vitals cadence migration behind rollback CVars.
- Celestial Vault owns the sky and time-of-day environment; legacy environment actors are disabled
  when the vault is present (ADR-0024).
- Natural spawning v1: deterministic RNG, category/global/local caps, solo distribution,
  loaded-column surface scan with real floor trace, weighted types, soft and hard despawn.
- Voxel A* navigation v1, native goal arbitration, expiring memory bank, staggered perception.
- Real enemy Blueprints for Zombie, Skeleton, Spider, Creeper, plus `BP_WeepingAngel`.
- Correct mob mesh facing through `MeshYawOffsetDegrees` (`-90°` for the Blender exports).
- Weeping Angel core: observation cone/latch, light gate, contact kill, 5 s breach, noise
  investigation, pose swapping, invulnerability flag, external-observer hook.
- GAS stats and combat v1: shared attribute set, instant/periodic effects, armor, stamina,
  melee/knockback, DOTs, death/respawn (ADR-0023).
- Entity records and activation v1 with soft despawn/persistence (ADR-0022, ADR-0025).
- 52 automation tests passing (2026-12-09).

## Critical Gaps (dependency order)

### 1. Chunk residency and simulation domains

Status: **Partial — v1 implemented 2026-12-08**
Reference: `server/level/DistanceManager.java`, `ChunkMap.java`, `FullChunkStatus.java`,
`ChunkLevel.java`
Current code: `AWorldGenerator::ActiveChunks` still owns the chunk actors, but a separate
`FChunkTicketManager` now derives explicit domains from tickets.

Implemented:

- `Loaded`, `Visible`, `BlockTicking`, `EntityTicking`, `CollisionActive` bit flags;
- ticket sources (`Player`, `POI`, `Persistence`, `Spawn`, `Teleport`, `Debug`);
- player tickets derived from render/simulation/collision radii;
- entity-ticking gates on natural spawning, generic mob updates, and Angel updates;
- pure tests for radius, union, removal, source clearing, and replacement.

Still missing:

- POI, persistence, spawn, and teleport tickets wired to real systems;
- chunk task priority from holder level;
- explicit unload/demotion transitions for activation records;
- chunk-level collision activation/demotion (chunk collision is currently always on; spawning
  requires the `CollisionActive` domain plus a real floor trace);
- migration of `ActiveChunks` state into the domain manager.

Blocks: reliable Angel dormancy, spawn caps, entity persistence, navigation snapshots, AI
activation, despawn, and save state.

### 2. Async voxel pipeline, paletted storage, heightmaps, and light

Status: **Partial / ADR only**
Reference: `PalettedContainer.java`, `Strategy.java`, `SimpleBitStorage.java`,
`LevelChunkSection.java`, `Heightmap.java`, `ChunkPyramid.java`, `ChunkGenerationTask.java`,
`LightEngine.java`, `ThreadedLevelLightEngine.java`
Current code: `uint8` block arrays, synchronous generation/remesh, column sky scans and torch
neighbourhood scans.

Missing:

- paletted section storage and packed words;
- heightmaps;
- asynchronous worldgen/light/meshing/collision;
- immutable snapshots and revision-validated publication;
- incremental sky/block light;
- removal of the unsafe `Async(...)` path that captures a chunk actor.

Blocks: 192-height performance, Angel light gate cost, spawn surface cost, remesh spikes, and
large render distances.

### 3. Scheduled block ticks and neighbour updates

Status: **Missing**
Reference: `LevelTicks.java`, `LevelChunkTicks.java`, `ScheduledTick.java`,
`CollectingNeighborUpdater.java`
Current code: no general scheduled block work; edits/explosions remesh immediately.

Missing:

- chunk-partitioned scheduled ticks;
- `(triggerTick, priority, stableOrder)` ordering;
- coalescing and processing budget;
- neighbour update queue;
- block-tick activation only in block-ticking chunks;
- fluids (deferred until a GDD approves them).

Blocks: breach polish, explosions, machinery, redstone-like systems, and low-cost large edits.

### 4. Entity records and activation

Status: **Partial — v1 implemented 2026-12-08**
Reference: `Entity.java`, `LivingEntity.java`, `Mob.java`,
`PersistentEntitySectionManager.java`, `DistanceManager.java`
Current code: mobs have stable ids and a persistent record; active Actors are a simulation layer.

Implemented:

- `FEntityRecord` (id, type, position, yaw, health, alive, persistent);
- `UEntityRecordSubsystem` with stable id allocation;
- `Actor ↔ Record` deactivation/reactivation at the `EntityTicking` boundary;
- deferred activation preserving saved type and health;
- death removes the record; deactivation keeps it;
- versioned `Entities.dat` save/load under `SaveGames/World_<seed>/`;
- activation pass every 0.5 s with an 8-record budget;
- identity and persistence tests, including a versioned file round-trip;
- Minecraft-style soft despawn: natural mobs farther than 32 blocks and idle for 30 s despawn
  with deterministic per-entity jitter; persistent POI/boss/Angel records never do. The
  `bPersistent` flag is captured and restored by the record.

Still missing:

- section spatial index for large record counts;
- entity memories, inventory, effects, and AI state in the record;
- “moved while away” coarse simulation;
- async record I/O and atomic replacement;
- category/difficulty-specific despawn rules (peaceful, named mobs, persistence overrides);
- entity records for non-mob actors.

Blocks: Angel nests, convergence, distant mob simulation, entity persistence, and multi-session
ecology.

### 5. AI goals, Brain, activities, and sensors

Status: **Partial**
Reference: `GoalSelector.java`, `WrappedGoal.java`, `Goal.java`, `Brain.java`,
`MemoryModuleType.java`, `Activity.java`, `Behavior.java`, `Sensor.java`,
`NearestLivingEntitySensor.java`, `PlayerSensor.java`
Current code: native goal scheduler, expiring memory bank, per-mob Unreal perception.

Missing:

- full `start / continue / tick / stop` goal contracts;
- exclusive control flags (`Move`, `Look`, `Jump`, `Target`);
- Brain activities and schedules;
- typed sensors with independent cadences;
- shared spatial broadphase;
- last-seen pathing and positive-perception retention;
- StateTree as the single decision authority;
- removal of the legacy `TickAIStateMachine` authority.

Blocks: scalable mob behavior, Angel/camera/NPC schedules, and server-authoritative AI.

### 6. Navigation and pathfinding

Status: **Partial**
Reference: `PathFinder.java`, `BinaryHeap.java`, `NodeEvaluator.java`,
`WalkNodeEvaluator.java`, `PathType.java`, `PathNavigation.java`
Current code: bounded Game Thread A* with step-up 1, drop 3, diagonal checks, partial paths,
chase repath, waypoint following, and stuck recovery.

Missing:

- worker execution over immutable snapshots;
- revision rejection;
- path cache reuse;
- per-node timeout;
- spider-specific evaluator;
- doors, water, and capability profiles;
- wander pathing;
- Angel path/breach target selection beyond adjacent trace.

Blocks: cave navigation, POI traversal, Angel entry selection, and 20+ mob scalability.

### 7. Spawn ecology and POIs

Status: **Partial — spawn v1 + soft despawn + chapel nest implemented**
Reference: `NaturalSpawner.java`, `LocalMobCapCalculator.java`, `SpawnPlacements.java`,
`SpawnPlacementTypes.java`, `MobSpawnSettings.java`, `MobCategory.java`,
`PoiManager.java`, `PoiSection.java`
Current code: solo spawn distribution with deterministic RNG, caps, physical floor validation,
movement/controller activation, Minecraft-style soft despawn, and a deterministic chapel Angel
nest. See ADR-0025/0027.

Implemented:

- deterministic cycle RNG: world seed + simulation tick + cycle + player index;
- global, category, and per-player local caps;
- single-mob spawns at independent random angles/distances around the player;
- predicted-height ±24-block check, real `ECC_WorldStatic` floor trace, and
  `EntityTicking | CollisionActive` gating;
- weighted types and mob Blueprint resolution;
- runtime AI controller spawn and `bRunPhysicsWithNoController` so mobs wander and chase;
- soft despawn at 32 blocks / 30 s idle with per-entity jitter; persistent POI/boss/Angel records;
- hard despawn at 128 blocks;
- chapel nest tickets: two persistent Angels anchored in the crypt, `NestId`-tagged, finite and
  saved across chunk unload/reload (ADR-0027).

Still missing:

- global caps scaled by eligible simulation chunks;
- biome/structure spawn tables;
- placement registry and reasons;
- name-tag/difficulty persistence exceptions;
- multi-player local caps;
- worker candidate generation over snapshots;
- Angel convergence and authored POI population beyond the chapel.

Blocks: a world that feels inhabited beyond the player's immediate radius, and the entire Angel
phase-2 pressure loop.

### 8. Items, stacks, inventory, and containers

Status: **Missing**
Reference: `ItemStack.java`, item components, `Inventory.java`, `Container.java`,
`AbstractContainerMenu.java`, `Slot.java`
Current code: block-proxy drops; quickslots use static global state and direct widget access.

Missing:

- item registry distinct from blocks;
- stack identity, count, max count, and components;
- authoritative player/container inventories;
- validated slot transactions and change IDs;
- UI view models with no inventory ownership;
- conservation tests across every transaction.

### 9. Crafting, smelting, and processing

Status: **Partial**
Reference: `RecipeManager.java`, `RecipeMap.java`, `Ingredient.java`,
`AbstractFurnaceBlockEntity.java`
Current code: one global furnace state and hardcoded block-ID mappings.

Missing:

- data-driven recipe registry and lookup cache;
- typed ingredients and recipe types;
- per-furnace persistent state;
- inventory transactions;
- scheduled/coarse processing updates.

### 10. Loot and experience

Status: **Partial**
Reference: `LootTable.java`, `LootParams.java`, `LootContext.java`,
conditions/functions under `world/level/storage/loot/`, `ExperienceOrb.java`
Current code: hardcoded mob drops and XP orb actors.

Missing:

- loot tables with explicit context;
- conditions, weighted entries, count ranges, and item functions;
- tool/killer/explosion context;
- despawn vs death loot distinction;
- unified loot/XP pipeline.

### 11. Attributes, effects, and damage

Status: **Partial — GAS combat v1 implemented 2026-12-08**
Reference: `AttributeMap.java`, `AttributeInstance.java`, `MobEffectInstance.java`,
`DamageSource.java`, `LivingEntity.java`
Current code: player and enemies share `UCharacterAttributeSet`, instant damage/healing effects,
periodic burning/poison, melee attacks, knockback, and a timed player respawn. See ADR-0023.

Implemented:

- one shared attribute schema: health, stamina, armor, attack power, move speed, damage, healing,
  poison;
- GAS on the player (through `UPlayerVitalSystem`) and on every `AMobCharacter`;
- instant damage/healing `UGameplayEffect`s with `Data.Damage` / `Data.Healing` SetByCaller tags;
- periodic burning/poison `UGameplayEffect`s with refresh-without-reset stacking;
- pre-attribute clamping for health, stamina, armor, and meta attributes;
- Minecraft armor mitigation with zero toughness;
- move-speed attribute applied to `CharacterMovement`;
- definition-driven armor/stamina for mobs and starting stats for the player;
- player melee on `IA_Break` with sweep, line-of-sight, tool damage, swing montage, cooldown, and
  controller-priority input consumption so mining does not trigger when a mob is targeted;
- mob grounding (mesh follows the capsule bottom, spawns require active collision);
- mob retaliation, melee/arrow knockback, spider poison, and player death/respawn;
- damage, healing, armor, stamina, DOT, melee, mob-attack, respawn, and real-player-Blueprint
  automation coverage.

Still missing:

- typed `DamageSource` / damage tags (fire, fall, magic, projectile, melee);
- generic status effects with amplifier, immunity, and arbitrary stacking rules;
- one cross-actor death pipeline (player and mob still own separate death handlers);
- gameplay cue notify paths and hit feedback (VFX/SFX, hit flash, camera shake);
- attribute and active-effect persistence in entity records and save data;
- GAS prediction and PlayerState-owned ASC for a future multiplayer build.

### 12. Save/load and asynchronous I/O

Status: **Partial**
Reference: `SerializableChunkData.java`, `RegionFileStorage.java`, `IOWorker.java`,
`SavedData.java`, `SavedDataStorage.java`, `DataFixers.java`
Current code: custom chunk delta files; save paths are not yet snapshot-first.

Missing:

- immutable save snapshots;
- worker encoding/compression;
- atomic replacement and backup;
- schema versioning and migrations;
- entity, inventory, scheduler, POI, and weather persistence;
- dirty tracking and autosave budget;
- corruption/recovery tests.

### 13. Biomes, structures, POIs, and NPC schedules

Status: **Partial — chapel v1 implemented**
Reference: `world/level/biome/`, `world/level/levelgen/structure/`, `structure/pools/`,
`PoiManager.java`, `PoiSection.java`, `Villager.java`, `world/entity/schedule/`
Current code: biome noise, deterministic region-grid chapel layout, chunk-local POI index,
two-Angel nest and save round-trip (ADR-0027). Other POI families, structure pools and NPC
schedules are absent.

Missing:

- other POI families and structure pools;
- NPC activity schedules and memories;
- colonist jobs, observation staffing, and power dependencies;
- POI/NPC activation beyond the chapel nest.

### 14. Weeping Angel production loop

Status: **Core component implemented; ecology missing**
Reference: project GDD + Minecraft observation patterns.

Implemented:

- player observation cone/range/head-torso trace;
- 0.15 s latch;
- `IsDark AND NOT IsObserved` gate;
- contact kill;
- 5 s adjacent breach;
- noise investigation;
- pose swapping;
- invulnerability flag;
- `SetExternallyObserved` hook.

Missing:

- Angel-specific runtime PIE verification of stalk/contact/breach (player/mob combat, knockback,
  spawn, and respawn are already PIE-verified);
- powered cameras with an operator;
- POI nests and convergence;
- Source death enabling damage;
- persistence/dormancy across unload;
- pathfinding around structures;
- authored placement in POIs;
- multi-observer and last-seen behavior.

### 15. Testing, diagnostics, and parity

Status: **Partial**
Reference: `gametest/`, `util/profiling/`, debug subscribers.

Current: 52 unit/logic tests, VoxelBench, telemetry, and PIE smoke checks for combat, spawn,
movement, grounding, and respawn.

Missing:

- world-level determinism tests across worker counts;
- differential optimized/reference tests;
- unload/cancellation/stale-publication race tests;
- inventory conservation/property tests;
- save schema/version tests;
- fixed-seed navigation/spawn benchmarks;
- Angel-specific runtime/behavior tests;
- automated PIE scenario runner (currently manual EngineWire calls).

## Explicit Non-Ports

These are not missing features; they are intentionally out of scope unless a GDD/ADR approves
them:

- Minecraft rendering architecture, Java networking protocol, UI toolkit, and Java serialization;
- redstone, fluids, dimensions, enchantments, and a feature-complete bestiary;
- villages/raids/advancements/stats/commands/realms;
- copied Java source text or Java object ownership.

## Recommended Implementation Order

| Priority | Package | Status / Why |
| --- | --- | --- |
| P0 | Chunk tickets + simulation domains | **Done v1 2026-12-08** — consumed by spawn/records |
| P0 | Entity records + activation/persistence | **Done v1 2026-12-08**, soft despawn added 2026-12-08 |
| P1 | **Async voxel pipeline + paletted storage + light** | **Next package** — performance, correct light/spawn queries |
| P1 | Brain activities + rank-two sensors + async navigation | Mob and Angel behavior at scale |
| P1 | Spawn ecology + POI nests + convergence | Makes the world and Angel phase-2 playable |
| P2 | Items/inventory/containers + recipes | Removes block proxies and UI coupling |
| P2 | Loot/XP + damage types + status effects | Combat/economy pipeline; GAS stats/combat v1 shipped (ADR-0023) |
| P3 | Async save/I/O + schema migrations | Reliable sessions and content evolution |

## First Implementation Package

Package implemented 2026-12-08:

1. [x] Add a pure chunk-ticket/domain manager with tests.
2. [x] Derive player tickets from render/simulation/collision radii.
3. [x] Expose domain queries from `AWorldGenerator`.
4. [x] Gate spawn candidates and mob/Angel updates on `EntityTicking`.
5. [x] Keep `RenderDistance` behavior intact; simulation distance is configurable.

Entity records v1 implemented 2026-12-08: stable ids, `Actor <-> Record` activation, death versus
deactivation semantics, and versioned `Entities.dat` persistence.

GAS stats v1 implemented 2026-12-08: shared `UCharacterAttributeSet`, instant damage/healing
effects, periodic burning/poison, player runtime ASC through `UPlayerVitalSystem` (no reparenting),
enemy ASCs, armor mitigation, and GAS-driven move speed. Combat v1 adds player melee on `IA_Break`
with Started+Ongoing consumption, mob retaliation, mutual knockback, spider poison, mob grounding,
solo spawn distribution, and timed player death/respawn. See ADR-0023. Mob persistence/soft despawn
v1 follows `Mob.checkDespawn` (ADR-0025): natural mobs idle beyond 32 blocks for 30 s despawn;
POI/boss/Angel records persist. Full suite **65/65** on 2026-12-12 (including the day/night
start test). Save v2 now stores player transform/vitals, time/weather, quick slots and POI
instances in an atomic `World.dat` (ADR-0026/0027); entity records have a chunk spatial index
and v2 nest membership; the furnace has slots and a time gate.

Next package: the async voxel pipeline, because entity records now need a world that can stream
and simulate chunks without synchronous generation/remesh stalls. No async pipeline or POI
population is removed or replaced by the v1 ticket/record/GAS/despawn packages.
