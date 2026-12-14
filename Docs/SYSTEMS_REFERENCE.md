# Systems Technical Reference — Lamplighter

This document details the C++ subsystem architecture, class hierarchy, delegates, input bindings, and integration pathways.

---

## Architecture Diagram

```
                       ┌─────────────────────────┐
                       │     AWorldGenerator     │
                       └────────────┬────────────┘
                                    │
       ┌────────────────────────────┼────────────────────────────┐
       │                            │                            │
       ▼                            ▼                            ▼
┌──────────────────────┐ ┌──────────────────────┐ ┌──────────────────────┐
│  UMiningQueueSystem  │ │UCraftingSmeltingSyst │ │UDayNightCycleSystem  │
└──────────────────────┘ └──────────────────────┘ └──────────────────────┘
       │                            │                            │
       ▼                            ▼                            ▼
┌──────────────────────┐ ┌──────────────────────┐ ┌──────────────────────┐
│  UMobSpawnerSystem   │ │     AChunkActor      │ │  ABlockHighlightActor│
└──────────────────────┘ └──────────────────────┘ └──────────────────────┘

 Player Pawn Components:
 ├── UBaublesSystem           (Dedicated 5-slot tool equipment)
 ├── UPlayerVitalSystem       (GAS stats, regen, stamina, armor, XP leveling)
 └── UQuickSlotsInventory     (9-slot quickbar, dynamic opacity, IA_DropItem launch)
```

---

## Subsystem APIs

### 1. `AWorldGenerator`
Core coordinator actor placed in the world.

- **Subsystems Created as Subobjects**:
  - `MiningQueueSystem`: Concurrent block destruction, tool tiers, queue limits.
  - `CraftingSmeltingSystem`: Recipe validation, smelting fuels, tool crafting upgrades.
  - `DayNightCycleSystem`: 20-minute cycle, directional sun rotation, daylight queries.
  - `MobSpawnerSystem`: Spawns hostile mobs in dark areas, torch avoidance, despawning.
- **Key Functions**:
  - `bool BreakBlockAtVoxel(int32 VoxelX, int32 VoxelY, int32 VoxelZ, uint8& OutDroppedBlockID)`: Destroys block, updates meshes, spawns physical Chaos destruction debris, spawns pickup, and consumes Baubles tool durability.
  - `void SpawnChaosBlockDestruction(const FVector& VoxelCenter, uint8 BlockID, const FVector& HitNormal, const FVector& HitPoint)`: Spawns and initializes non-deterministic physical Chaos debris for broken blocks.
  - `bool QueueBlockBreakAtVoxel(int32 VoxelX, int32 VoxelY, int32 VoxelZ, float MiningForceOverride)`: Queues block break, automatically querying `UBaublesSystem` for optimal tool force if override is unset.
  - `bool PlaceBlock(const FVector& WorldLocation, uint8 BlockID)`: Validates placement (including torch resting constraints) and updates meshes.
  - `EPlaceBlockResult TryPlaceBlock(...)`: Full placement pipeline; with `bConsumeItem` it decrements the selected quick slot and refreshes the HUD (CRAFT-01i), so the placed item cannot leave a ghost icon behind.
  - `bool InteractWithTargetBlock()`: Proximity right-click interaction with Crafting Tables and Furnaces.
  - `int32 PurgePlacedTables()`: Debug/bench cleanup of crafting-table blocks around the local player.
  - `uint8 GetTargetedBlockType() const`: Returns targeted block ID for UI decisions.
  - `void EnsureDropItemBound()`: Automatically binds `IA_DropItem` on the player pawn's `UEnhancedInputComponent` to execute `DropItemFromInventory`.
  - `int32 SetRenderDistance(int32 NewRenderDistance)`: Runtime render-distance change (Minecraft-style). Clamps to `[MinRenderDistance = 2, MaxRenderDistance = 64]`, persists the value to `GameUserSettings.ini` under `[Lamplighter.GameSettings] RenderDistance`, and re-runs chunk streaming when a player chunk is known. Returns the effective value.
  - `int32 GetRenderDistance() const`: Effective render distance in chunks (radius).
  - `bool SetFastLeaves(bool bNewFastLeaves)`: Stores the player's leaf rendering preference and persists it to `GameUserSettings.ini` under `[Lamplighter.GameSettings] FastLeaves`. **Currently has no visual effect**: leaf-to-leaf culling is disabled because it produced a hollow canopy with the alpha-tested leaf texture, so calling it does not remesh anything. Returns the effective value.
  - `bool GetFastLeaves() const`: Current stored leaf rendering preference.
  - `bool IsBlockTransparent(uint8 BlockID) const`: Both the "can you see through it" query and the face-culling rule — a face is generated when the neighbouring block is transparent. There is no separate `IsFaceVisible`; a face behind a leaf is always generated because the leaf texture is alpha-tested.
  - `const FVoxelFrameStats& GetLastFrameStats() const`: Streaming cost measured during the previous tick (streaming / generation / mesh / remesh milliseconds plus chunk counters). Diagnostic only.
  - `int32 GetActiveChunkCount() const`, `int32 GetPendingGenerationCount() const`, `int32 GetPendingRemeshCount() const`: Streaming queue depths for diagnostics and the benchmark.
  - `void SetBlockGenerated(int32 X, int32 Y, int32 Z, uint8 BlockID)` / `void SetBlockWithMetaGenerated(...)` on `AChunkActor`: world-generation writes that do not flag the chunk as modified (see ADR-0002).
  - `void UpdateCrackMining(const FIntVector& VoxelCoord, float Progress01)`: Blueprint-callable crack-overlay driver. Destroys overlays left on any other voxel, then spawns the overlay for that voxel if needed and advances it to `GetStageFromProgress(Progress01)`. An invalid, air or Bedrock voxel destroys the overlay at that spot instead. See §14 and ADR-0003.
  - `void ClearCrackMining()`: Destroys every live `ABlockCrackActor`. Called when mining is cancelled.
  - `float GetBlockBreakTimeAtVoxel(const FIntVector& VoxelCoord, float MiningForce = 0.0f) const`: `BlueprintPure`. Break time in seconds from the `Durability` column of `Block_DataTable`, using the same formula as the break test. Blueprint divides `BreakTime` by this value to obtain `Progress01`.
- **Settings**:
  - `RenderDistance` (chunks, radius): default `8`, editable in the details panel, clamped 2–64. Restored from `GameUserSettings.ini` at `BeginPlay` before the first streaming pass; a missing entry falls back to the default.
  - `bFastLeaves`: default `true`. Player-facing leaf rendering preference; restored from `GameUserSettings.ini` at `BeginPlay` before the first generation pass. Stored only — it does not change the mesh today (see above).
- **Delegates**:
  - `OnCraftingTableOpened`: Broadcast when player right-clicks a Crafting Table within 4 blocks.
  - `OnFurnaceOpened`: Broadcast when player right-clicks a Furnace within 4 blocks.
  - `OnCrackStageChanged(FIntVector VoxelCoord, int32 Stage)`: Broadcast by `UpdateCrackMining` only when the displayed crack stage actually changes (see §14).

### 1.1 Voxel benchmark (`UVoxelBenchSubsystem`)

Diagnostic harness for the voxel performance plan. It samples one `AWorldGenerator` per frame
and writes a CSV to `Saved/Profiling/VoxelBench-<label>-<timestamp>.csv`.

- **Why it exists**: every optimisation claim in `Docs/architecture/voxel-performance-plan.md`
  must be backed by a measured before/after. This is the measuring instrument.
- **Cost when idle**: none. `IsTickable()` returns false unless a recording is running.
- **Start / stop**: console `mdw.Bench.Start [label]`, `mdw.Bench.Stop`, `mdw.Bench.Marker <text>`;
  Blueprint via `StartRecording` / `StopRecording` / `AddMarker`; automatically with the
  `-VoxelBench` command-line switch or `mdw.Bench.AutoStart 1`.
- **Standalone auto-run**: `-VoxelBench -VoxelBenchWarmup=<seconds> -VoxelBenchFrames=<n>
  -VoxelBenchQuit [-VoxelBenchLabel=<name>]` waits for `IsWorldLoadComplete()`, then the warmup,
  records exactly `n` frames, writes the CSV and exits. This is the editor-free performance oracle.
- **CSV columns**: sample, elapsed seconds, frame ms, **game-thread ms, render-thread ms, GPU ms,
  RHI-thread ms, draw calls, primitives**, active chunks, pending generation, pending remesh,
  chunks generated/remeshed this frame, per-stage milliseconds (streaming, generation, mesh,
  remesh), player position, render distance, fast-leaves flag, optional marker.
- **On stop** it logs the headline summary: frame count, duration, average/p50/p95/p99/max frame
  time, how many frames exceeded 16.7 ms and 33.3 ms, and the p50/p95 game, render and GPU times.
- **Caveat**: PIE numbers include the editor's Slate windows; use a standalone run for GPU/UI and
  shipping budgets. Evidence: `production/evidence/standalone-runtime-benchmark-2026-12-12.md`.
- **Scope**: Game and PIE worlds only; the editor preview world has no gameplay streaming.

### 1.2 World simulation foundation (`UWorldSimulationSubsystem`)

Deterministic fixed-step authority introduced by
`Docs/architecture/adr-0020-deterministic-multicore-simulation.md`. It runs in Game and PIE worlds
on the Game Thread.

- **Today (package 1)**: shadow mode only. It advances a 20 Hz pure fixed-step clock, schedules
  synthetic per-path cadence probes in a deterministic partitioned queue, and compares expected
  counts with observed legacy tick/timer counts. It never calls gameplay code and removes no
  existing timer.
- **Settings**: `UWorldSimulationSettings` (`Project Settings > Game > World Simulation`) provides
  fixed-step Hz, catch-up bounds, work budget, and probe periods.
- **Instrumentation**: world streaming, day/night, player vitals, mob spawner, mob update, and mob
  sunlight paths record one observed execution and expose Unreal Insights scopes.
- **Chunk domains**: `AWorldGenerator` derives `Loaded`, `Visible`, `BlockTicking`,
  `EntityTicking`, and `CollisionActive` from `FChunkTicketManager` player tickets. Spawning,
  generic mob updates, and Angel updates require `EntityTicking`; simulation distance is capped
  by render distance.
- **Entity records**: `UEntityRecordSubsystem` gives every mob a stable id and `FEntityRecord`.
  Actors leaving `EntityTicking` are captured into records and destroyed; records whose chunks
  become simulated are reactivated with preserved type/health. Records are indexed by chunk
  (`RecordsByChunk`) so activation visits only chunks that hold records and picks candidates by
  ascending entity id. Records persist in `SaveGames/World_<seed>/Entities.dat` (versioned
  binary). Queries: `GetRecordCountInChunk`, `GetRecordsInChunk`, `GetRecordChunk`.
- **Diagnostics**: `mdw.Sim.DumpTelemetry` logs scheduler counters and observed cadence per path.
- **Reference capture**: `mdw.Sim.Reference.Start [label] [seconds] [quit]` /
  `mdw.Sim.Reference.Stop` writes a per-frame CSV to `Saved/Profiling/`. Headless equivalent:
  `-SimReference=label:seconds -SimReferenceQuit`. First baseline:
  `Docs/architecture/simulation-reference-baseline-2026-12-07.md`.
- **Cadence migration**: day/night and player vitals can run from the scheduler through
  `ISimulationCadenceReceiver`. Rollback CVars: `mdw.Sim.MigrateDayNight` and
  `mdw.Sim.MigrateVitals`; master `mdw.Sim.MigrateAll` forces both for reference runs, so set it
  to `0` before using per-path rollback. Default is `0` (legacy timers) until state equivalence is
  automated. A missing receiver or disabled scheduler automatically restores the legacy path.
- **Tests**: `Lamplighter.Simulation.*` covers frame-rate independence, catch-up bounds,
  deterministic ordering, coalescing, budget deferral, and inactive partitions.
- **Not implemented yet**: worker domains, snapshots, command buffers, chunk tickets, and
  migration of gameplay timers. Those remain gated by
  `Docs/architecture/minecraft-reference-porting-plan.md`.

---

### 2. `AChunkActor`
Renders an individual $16 \times 16 \times 64$ chunk.

- **Components**:
  - `ProceduralMesh`: Solid blocks with `QueryAndPhysics` collision.
  - `NonSolidMesh`: Non-solid blocks (Torches) with `QueryOnly` collision, `Overlap` for Pawns, `Block` for WorldStatic traces.
- **Key Functions**:
  - `GenerateMeshData(FChunkMeshData& SolidMesh, FChunkMeshData& NonSolidMesh)`: Traverses blocks, culls occluded faces, assigns texture indices into `Global_Textures_Array`.
  - `ApplyMeshData(const FChunkMeshData& SolidMesh, const FChunkMeshData& NonSolidMesh)`: Uploads buffers (`UV0` face coordinates + `UV1.X` slice index) to procedural mesh sections.
  - `GetBlockIconTexture(int32 InBlockID)`: Static helper resolving high-res 32×32 Patrix block textures (`/Game/Patrix_Texture_Pack/textures/block/`) with fallback to `/Game/Textures/Blocks/`.
  - `GetBlockIconFromSlice(int32 TextureSliceIndex)`: Resolves 2D icons from the 37 Texture2DArray slices (mapping slice 30 to `oak_leaves`).
  - `GetTargetedBlockBreakTime(float MiningForce)`: Computes exact break duration:
    $$\text{BreakTime} = \frac{\text{BlockDurability}}{\text{EffectiveMiningForce}}$$
    Differentiates Hand mining force ($1.0$) from equipped tool mining speed queried via `BaublesSystem`.
  - `GetHandMiningForce()`: Returns $1.0\text{f}$ (base hand mining force).
  - `GetCurrentBestToolMiningForce()`: Returns the mining force of the best equipped tool in Baubles matching the targeted block.

---

### 3. `UQuickSlotsInventorySystem`
Quickbar inventory management, dynamic opacity, and item drop launching.

- **Functions**:
  - `TryAddItemToPlayerInventory(AActor* PlayerActor, uint8 BlockID, int32 Count, int32& OutRemainingCount)`: Stacks items up to 64, finds first empty slot, and updates HUD.
  - `RefreshQuickSlotVisual(UUserWidget* QuickSlotsWidget, int32 SlotIndex, uint8 BlockID, int32 ItemCount, const FName& BlockName)`:
    - Sets slot texture and item name text. A slot is filled when `ItemCount > 0` and either the
      block id or the authoritative item id is valid, so non-block items (ingots, coal, sticks)
      no longer disappear from the HUD; the icon comes from `FItemRegistry::Get().GetIcon` and
      falls back to the block texture.
    - **Dynamic Opacity Rule**: When item present, `SetRenderOpacity(1.0f)` and `SetVisibility(Visible)`. When empty, `SetRenderOpacity(0.0f)` and `SetVisibility(Hidden)`.
    - Count text is only drawn when the `WB_QuickSlots` asset provides a matching text widget;
      the current asset has icons/ItemName only, so stack counts are UI-01 restyle work.
  - `DropItemFromInventory(AActor* PlayerActor, int32 SlotIndexOverride)`:
    - Contextual: In gameplay, drops 1 item from the selected quickslot (`SelectedID - 1`). In an inventory/container panel, drops from the mouse-hovered slot.
    - Decrements stack count by 1 (clearing slot when empty).
    - Spawns and launches `ABlockItemPickup` 2.5 blocks forward with realistic 3D launch physics.
  - `UpdateSlotOpacity(UWidget* SlotWidget, bool bHasItem)`: Blueprint-callable helper to set widget opacity to `1.0` or `0.0`.
  - `UpdateAllQuickSlotOpacities(UUserWidget* QuickSlotsWidget)`: Refreshes all 9 quickslots on `WB_QuickSlots`.
  - `SetHoveredInventorySlot(int32 SlotIndex, uint8 BlockID, UObject* SourceContainer)`: Tracks mouse hover for custom container panels (chest, crate, barrel, backpack).
  - `ClearHoveredInventorySlot()`, `GetHoveredSlotIndex()`, `IsInInventoryPanel(AActor* PlayerActor)`.
  - `GetQuickSlotData(int32 SlotIndex)`, `SetQuickSlotData(int32 SlotIndex, const FQuickSlotData& InData)`, `GetAllQuickSlots()`.
  - `RemoveItemFromPlayerInventoryById(AActor* PlayerActor, int32 ItemID, int32 Count)`: consumes an exact count across slots, clears empty slots, refreshes the HUD; used by the crafting grid and future slot transactions.
  - `RemoveItemFromPlayerInventorySlot(AActor* PlayerActor, int32 SlotIndex, int32 ItemID, int32 Count)`: slot-specific removal for drag/drop sources; only the requested slot changes.
  - `RefreshPlayerQuickSlotHud(AActor* PlayerActor)`: refreshes all nine HUD slots after a direct `SetQuickSlotData` write.
  - `SetSelectedQuickSlotIndex(UUserWidget* QuickSlotsWidget, int32 SlotIndex)`: calls the HUD's `SelectedSlotID` custom event (same path as a number key) and mirrors `SelectedID`/`SelectedSlotID` as a fallback.
- **Stack counts (UI-01b)**: `UQuickSlotCountOverlay` draws `×N` over `ImageItem1..9` from the live
  image geometry (0.2 s refresh, DPI-aware, hit-test invisible). It skips slots whose HUD already
  provides a count text widget, so a future UI-01 restyle can replace it cleanly.

---

### 4. `ABlockItemPickup` (`AActor`)
Physical voxel item drops in the world.

- **Visuals**: Procedural mini-voxel cube (25cm) with texture coordinates matching the dropped block's Texture2DArray slice.
- **Dynamics**:
  - `LaunchPickup(const FVector& InVelocity, float InCooldown = 1.2f)`: Launches pickup with initial 3D velocity vector, gravity ($1200\text{ cm/s}^2$), air drag, and floor sweep collision.
  - `PickupCooldown`: Prevents player from instantly picking up dropped items while in mid-air.
  - Magnet pull towards player when within 250cm (after cooldown expires).
  - Merges with nearby pickups of the same BlockID.

---

### 5. `AChaosBlockDestructionActor` (`AActor`)

> **Naming warning.** The class is named "Chaos" but it does **not** use the Chaos
> destruction or rigid-body solver. It is a hand-written ballistic debris simulation
> built on a single `UProceduralMeshComponent`. Do not look for `Chaos::` types in this
> file, and do not document it as Chaos destruction. A rename is tracked as tech debt.

Ballistic voxel debris system. Breaking a block spawns a short-lived burst of small
textured fragments that tumble and settle.

- **Fragmentation**: 32–44 small fragments per broken block, roughly 5–9 cm across
  (`FBlockDestructionParticle::HalfExtents` defaults to 3.5 UU). Fragments are **not**
  convex fracture cells and carry no per-fragment collision component.
- **Visual texture mapping**:
  - Outer faces reuse the broken block's exact sub-UV face coordinates and `Texture2DArray` slice, so debris matches `M_Global`.
  - Freshly exposed faces sample an interior slice (Dirt under Grass, planks under logs, stone under ores), resolved by `ResolveBlockTextures()` against `Block_DataTable`.
- **Simulation**: manual integration, not the physics engine.
  - Per-tick velocity integration with `GravityStrength = 1350 cm/s²`.
  - Per-particle ground sweeps against world geometry; `bIsGrounded` latches when a fragment settles.
  - Initial burst is biased by the mining strike normal and hit point, plus upward pop and randomized angular velocity.
  - All fragments share one `UProceduralMeshComponent`; buffers are rebuilt each tick, so the whole burst costs one draw call.
- **Lifecycle**: `SimulationLifetime = 2.0 s` of tumbling, then a `FadeDuration = 0.8 s` shrink-and-fade, then the actor destroys itself.
- **Tunables** (all `EditAnywhere`): `BlockScale`, `SimulationLifetime`, `FadeDuration`, `GravityStrength`.

---

### 6. `UBaublesSystem` (`UActorComponent`)
Player equipment component managing dedicated tool slots.

- **Slots**:
  - `FToolInstance PickaxeSlot`
  - `FToolInstance ShovelSlot`
  - `FToolInstance AxeSlot`
  - `FToolInstance HoeSlot`
  - `FToolInstance SwordSlot`
- **Key Functions**:
  - `bool EquipTool(const FToolInstance& Tool)`: Equips tool to its dedicated slot based on `Tool.ToolType`.
  - `FToolInstance UnequipTool(EToolType SlotType)`: Removes and returns tool from slot.
  - `float GetBestMiningForce(uint8 BlockID) const`: Returns mining speed multiplier of the equipped tool specialized for `BlockID`.
  - `bool ConsumeToolDurability(uint8 BlockID)`: Deducts 1 durability point from the appropriate tool.
  - `float GetAttackDamage() const`: Returns sword combat damage bonus (or 1.0 fist damage).
  - `void ToggleBaublesUI()`: Toggles UI state and broadcasts `OnBaublesToggled`.
- **Delegates**:
  - `OnToolEquipped(EToolType SlotType, const FToolInstance& ToolData)`
  - `OnToolUnequipped(EToolType SlotType, const FToolInstance& ToolData)`
  - `OnBaublesToggled(bool bIsOpen)`

---

### 7. `FToolInstance` (`ToolTypes.h`)
Structure representing an individual tool instance.

- **Properties**: `ToolType`, `ToolTier`, `CurrentDurability`, `MaxDurability`.
- **Key Functions**:
  - `static UTexture2D* GetToolIconTexture(EToolType Type, EToolTier Tier)`: Returns 32×32 Patrix item icons for all tool combinations (`wooden_pickaxe` to `netherite_pickaxe`).
  - `UTexture2D* GetIconTexture() const`: Instance helper.
  - `float GetBaseMiningForce() const`: Returns tier multiplier (Wood: 2×, Stone: 4×, Iron: 6×, Diamond: 10×, Obsidian: 15×).
  - `float GetEffectiveMiningForce(uint8 BlockID) const`: Evaluates tool specialization against block category.

---

### 8. `UPlayerVitalSystem` (`UActorComponent`)
Player vitals facade over GAS plus XP progression. See ADR-0023.

- **GAS ownership**: resolves the owning Pawn's `UAbilitySystemComponent`; creates and registers
  one when absent, then adds the shared `UCharacterAttributeSet`. The existing player Blueprint
  needs no reparenting.
- **Shared attributes**: `Health`, `MaxHealth`, `Stamina`, `MaxStamina`, `Armor`, `AttackPower`,
  `MoveSpeed`, and the `Damage`/`Healing`/`Poison` meta attributes.
- **Properties**:
  - `MaxHealth = 20.0f`, `CurrentHealth = 20.0f` (mirror)
  - `MaxStamina = 100.0f`, `CurrentStamina = 100.0f` (mirror), `StaminaRegenRate = 10.0f`
  - `Armor = 0.0f` (starting, clamped 0–20), `AttackPower = 1.0f` (starting)
  - `bRegenEnabled = true`, `RegenRate = 0.25f` (1 HP every 4s)
  - `bAutoRespawn = true`, `RespawnDelaySeconds = 3.0f`
  - `CurrentXP = 0`, `XPToNextLevel = 7`, `Level = 0`, `XPProgress = 0.0f`
- **Key Functions**:
  - `float ApplyDamage(float DamageAmount, AActor* DamageSource)`: applies armor mitigation, then
    an instant `UCharacterDamageEffect`; returns actual health lost.
  - `float Heal(float HealAmount)`: applies `UCharacterHealingEffect`; returns actual health
    restored.
  - `bool ApplyBurning(float Duration, float DamagePerTick)`: periodic fire DOT through GAS.
  - `bool ApplyPoison(float Duration, float DamagePerTick)`: periodic poison DOT; clamps at 1 HP.
  - `void ClearDamageOverTime()`: removes active burning and poison (used on respawn).
  - `bool ConsumeStamina(float)`, `float RestoreStamina(float)`: GAS stamina writes.
  - `void SetArmor(float)`, `void SetAttackPower(float)`: GAS stat writes.
  - `void AddXP(int32 Amount)`: awards XP, advances level using $XP = 7 + (Level \times 3)$.
  - `void Respawn(const FVector& SpawnLocation)`: restores full health through GAS, clears DOTs,
    restores movement, and teleports.
- **Death**: `HandleDeath` stops movement, broadcasts `OnPlayerDied`, and schedules an automatic
  respawn above the predicted terrain at the death column after `RespawnDelaySeconds`.
- **Delegates**:
  - `OnHealthChanged(float NewHealth, float MaxHealth, float DamageAmount)`
  - `OnStaminaChanged(float NewStamina, float MaxStamina)`
  - `OnXPChanged(int32 CurrentXP, int32 XPToNextLevel, int32 Level)`
  - `OnLevelUp(int32 NewLevel)`
  - `OnPlayerDied()`

#### GAS attribute set and effects (`GAS/`)

- `UCharacterAttributeSet` is shared by the player and every enemy: `Health`, `MaxHealth`,
  `Stamina`, `MaxStamina`, `Armor`, `AttackPower`, `MoveSpeed`, plus the `Damage`, `Healing`, and
  `Poison` meta attributes. `PreAttributeChange` clamps health/stamina to their maxima, armor to
  `[0, 20]`, and meta attributes to `>= 0`.
- `UCharacterDamageEffect` and `UCharacterHealingEffect` are instant `UGameplayEffect`s using the
  native SetByCaller tags `Data.Damage` and `Data.Healing`. `PostGameplayEffectExecute` consumes
  the meta attribute, resets it, and clamps Health.
- `UCharacterBurningEffect` and `UCharacterPoisoningEffect` are periodic effects (1 s period,
  1 damage/tick by default) using `Data.Damage` and `Data.Poison`. Burning can kill; poison clamps
  health at 1. Both refresh their duration without resetting the tick timer.
- Armor mitigation uses the zero-toughness Minecraft formula:
  `damage * (1 - min(20, max(armor / 5, armor - damage / 2)) / 25)`.
- `MoveSpeed` changes are applied to `UCharacterMovementComponent::MaxWalkSpeed`.

#### Player melee combat (`UPlayerVitalSystem` + `AWorldGenerator`)

- `AWorldGenerator::EnsureMeleeBound()` binds `IA_Break` **Started and Triggered** on the
  **PlayerController's** `UEnhancedInputComponent`, which has higher priority than the Pawn. Each
  tick, `UpdateMeleeInputConsumption()` checks the crosshair with
  `UPlayerVitalSystem::FindMeleeTarget`; when a mob is in reach, both bindings consume the action so
  the Blueprint destroy graph (which listens to Started **and Ongoing**) cannot start mining the
  block behind the mob. When no mob is targeted, consumption is off and the Blueprint miner receives
  the click normally.
- `UPlayerVitalSystem::TryMeleeAttack()` sweeps a 35 cm sphere on `ECC_Pawn` up to
  `MeleeAttackRange` (300 cm), rejects targets without line of sight or outside a 0.35 forward dot,
  then calls `AMobCharacter::ApplyMobDamage`. It ignores attacks while the mouse cursor is shown.
- Damage is `max(UnarmedAttackDamage = 3, equipped sword damage)` plus any attack power above 1.
  `MeleeAttackCooldown = 0.35 s`.
- On hit, the mob receives a 400 cm/s horizontal + 200 cm/s vertical knockback and sets the player
  as its memory target, so it retaliates.
- `AGameplayPlayerController::TryMeleeAttack()` remains a thin wrapper for UI/Blueprint callers.

---

### 9. `UDayNightCycleSystem` (`UActorComponent`)
Manages planetary daylight progression, sunlight calculations and the weather state machine
(Clear, Overcast, Rain, Fog, Ash Storm). See `design/gdd/weather-system.md` and ADR-0016.

- **Properties**:
  - `CycleDurationSeconds = 1200.0f` (20 minutes)
  - `TimeOfDay` in $[0.0, 1.0)$
  - `SunLightActor`: Reference to Directional Light actor rotated with the sun.
  - Weather tuning knobs: `WeatherTransitionDuration`, `FogDensityMax`, `AshStormProbability`,
    `ClearSkyProbability`, `RainParticleRate`, `AshParticleRate`, `MobAggressionFogMultiplier`,
    `MinWeatherDurationSeconds`.
  - Runtime state: `CurrentWeather`, `TargetWeather`, `bWeatherTransitioning`,
    `WeatherTransitionAlpha`, `WeatherTimeRemaining`, and interpolated `CurrentFogDensity`,
    `CurrentAmbientLightFactor`, `CurrentSurfaceWetness`, `CurrentMobSpawnRateMultiplier`,
    `CurrentMobAggressionMultiplier`.
- **Key Functions**:
  - `bool IsDay() const` / `bool IsNight() const`
  - `float GetSkyLightIntensity() const`: Returns daylight factor $[0.0 - 1.0]$ (weather-modulated).
  - `float GetSunPitchAngle() const`: Calculates sun pitch in degrees.
  - `FString GetTimeString() const`: Formatted clock string (e.g., "Day 2, 14:30").
  - `EWeatherState GetWeatherState()` / `GetTargetWeatherState()`
  - `float GetFogDensity()`, `GetAmbientLightFactor()`, `GetSurfaceWetness()`
  - `float GetMobSpawnRateMultiplier()`, `GetMobAggressionMultiplier()`
  - `float GetVisibilityBlocks()`
  - `void SetWeather(EWeatherState, bool bImmediate)`
  - `FWeatherStateParams GetWeatherParams(EWeatherState)`
  - `void SaveWeatherState(...)` / `void LoadWeatherState(...)`
- **Delegates**:
  - `OnTimeChanged(TimeOfDay, bIsDay)`
  - `OnWeatherChanged(NewWeather, OldWeather)`
  - `OnWeatherTransitionStarted(FromWeather, ToWeather, Duration)`
  - `OnFogDensityChanged(FogDensity)`
- **Environment binding**: resolves `DirectionalLight`, `SkyLight`, `SkyAtmosphere`, and
  `ExponentialHeightFog` at BeginPlay when references are empty. Hides the static
  `SM_SkySphere` when a SkyAtmosphere exists and corrects the map's magenta Rayleigh color.
- **Lighting**: sun pitch/yaw follows `min(-sin(TimeOfDay*2π)*90, 0)` and `TimeOfDay*360-90`.
  Sun intensity is `3.5 * GetSkyLightIntensity()` and the light is hidden at night. SkyLight
  intensity is `max(0.08, 1.2 * GetSkyLightIntensity())`.
- **Fog**: drives the real `ExponentialHeightFog` density
  (`0.001 + CurrentFogDensity² * 0.05`, ×1.4 at night) and color.
- **Rain/ash**: `UWeatherParticleFieldComponent` instanced fields follow the player, with
  indoor suppression. The old Niagara components are not used by default.
- **Visual audit**: `-VisualAudit` or `mdw.VisualAudit` captures noon, night, rain, fog, ash,
  and mobs into `Saved/Screenshots/VisualAudit/`.
- **Commands**: `mdw.Env.SetTime <0..1>`, `mdw.Env.SetWeather <0..4> [immediate]`,
  `mdw.Env.ForceWeatherVisuals 0|1`.

---

### 10. `UMobSpawnerSystem` (`UActorComponent`)
Handles natural creature density with deterministic, capped solo spawns distributed around the
player. GDD: `design/gdd/natural-spawning.md`.

- **Properties**:
  - `MaxMobCap = 20` (global), `ActiveSpawnCategory = Monster`
  - `CategorySettings`: per-category `MaxMobs` (20), `LocalCap` (12 within 64 blocks),
    attempts/cycle (6), group size (1–1 by default), light band (0–6), and weighted type table.
  - `bSoloSpawnDistribution = true`: forces single-mob spawns and independent random positions
    around the player; existing maps with serialized 1–4 groups are clamped at BeginPlay.
  - `MinSpawnDistance = 2400.0f` (24 blocks), `MaxSpawnDistance = 12800.0f` (128 blocks)
  - `SpawnInterval = 2.0f`, `TorchLightRadius = 5` blocks
- **Key Functions**:
  - `int32 CalculateLightLevel(const FIntVector& VoxelPos) const`: Combines torch proximity with sky exposure to compute 0–15 light level.
  - `AMobCharacter* SpawnMob(TSubclassOf<AMobCharacter> MobClass, const FVector& Location)`: Instantiates a mob from a Blueprint class (BP_Mob_*) resolved via DT_Mobs / `MobClasses`, then spawns its default AI controller.
  - `AMobCharacter* SpawnMobByType(EMobType MobType, const FVector& Location)`: Legacy fallback (deprecated).
  - `GetActiveMobCountInCategory(Category, Center, RadiusBlocks)`: living count used by local caps.
  - `IsSpawnableFloorBlock(BlockID)`: rejects water, foliage, glass, bedrock, torches, fences, and doors.
  - `ProcessSpawnCycle()`: seeds `FMobSpawnCycleRandom` from world seed + simulation tick +
    cycle + player index, validates loaded columns, then spawns one mob per attempt at a new
    random angle/distance.
  - `ResolveSpawnColumn()`: requires a predicted-height match (±24 blocks), a real
    `ECC_WorldStatic` floor trace, and `EntityTicking | CollisionActive` before spawning.
- **Determinism**: no `FMath::Rand` in the natural cycle; angle, distance, type, group size, yaw,
  and jitter all come from the seeded stream.
- **Validation**: `Lamplighter.Mob.SpawnConditions` covers defaults, floor classification,
  caps, weighted selection, group bounds, and seed reproduction.

---

### 10.1 Weeping Angel (`BP_WeepingAngel` + `UWeepingAngelComponent`)

The primary predator. It is a child of `AMobCharacter` with a `StaticMeshComponent` pose mesh
and a native behavior component. It does not use the generic mob goal scheduler.

- **Movement gate**: `IsDark AND NOT IsObserved`; a lit room at night freezes it.
- **Observation**: player FOV 55° half-angle, 25-block range, head/torso occlusion trace, 0.15 s
  latch. `SetExternallyObserved` is the future camera/operator hook.
- **Contact**: instant player kill at 1.5 blocks.
- **Breach**: one adjacent non-bedrock block per 5 s while blocked and unobserved.
- **Hearing**: binds `AWorldGenerator::OnNoiseEmitted`; wall attenuation is 4 blocks per solid.
- **Poses**: swaps between Idle/Stalk/Attack static meshes by state.
- **Invulnerability**: `FMobDefinition::bInvulnerable` until `SetInvulnerable(false)`.
- **Asset**: `Content/Blueprints/Mobs/BP_WeepingAngel.uasset`.
- **PIE validation (2026-12-12)**: stalk, observation latch/statue, contact kill, breach and
  dormancy all observed in `Lvl_FirstPersonTest`; see
  `production/evidence/ai-01-angel-pie-2026-12-12.md`. Two runtime bugs were fixed: the
  `DayNight` reference was never re-resolved when the component began play before the mob's
  world generator, and `HasLineOfSightTo()` treated any blocking hit as visibility instead of
  occlusion.
- **Tests**: `Lamplighter.Angel.ObservationRules`, `Lamplighter.Angel.Definition`.

### 10.2 Elemental mobs (`ARockElementalCharacter`, `AEyeElementalCharacter`)

Static-mesh replacements for the Zombie and Skeleton, added 2026-12-09. Both hide the inherited
skeletal mesh and are direct children of `AMobCharacter`.

- **Rock Elemental**: `SM_RockElemental` boulder on `RockBody`; 40 HP, 4 armor, 5 damage,
  110 cm/s, 1.9 m contact range, 2.0 s cooldown; generic scheduler, no per-frame tick. Capsule
  100/55. Drops cobblestone (2–4, always) and iron ore (1, 15%). 8 XP.
- **Eye Elemental**: `SM_EyeElemental` eye + eight `SM_EyeElemental_Stone_A..H` clusters. Hovers
  55 cm above the capsule bottom, bobs and sways, and orbits each stone cluster with independent
  yaw speed, height band, bob, tilt and phase (`FEyeStoneOrbitSettings`). Flying drift keeps
  7–15 m from the player. Custom attack state machine: 1.15 s charge → 1.35 s laser (3 damage
  every 0.3 s, 24 m range, line-of-sight blocked) → 2.6 s recovery. 30 HP, 2 armor, 32 m
  detection, 12 XP. Drops cobblestone (1–2) and emerald ore (1, 40%).
- **Beam actor**: `AEyeElementalBeam` draws the core/glow cylinders, muzzle/impact flares, pink
  point lights, and an `NS_LightningStatic` impact crackle. The eye charge/muzzle uses the full
  Fab **RocketThrusterExhaustFX** `NS_RocketExhaust_Violet` system, time-boxed to the charge and
  the first 0.3 s of the shot because of its particle and light cost. A lightweight
  `NS_EyeLaserPlasma` variant is kept as a fallback. Damage remains on the elemental.
- **Placement**: `MobSpawnerSystem` default weights are Rock 40 / Eye 25 / Spider 20 / Creeper 15,
  with class paths `BP_Mob_RockElemental` and `BP_Mob_EyeElemental`.
- **Tests**: `Lamplighter.Mobs.ElementalDefinitions`, `Lamplighter.Mobs.EyeStoneOrbit`.

### 11. `AMobCharacter` (`ACharacter`)
Autonomous hostile creature pawn.

> ADR-0009: `bCanEverTick = false`. Sunlight burn runs on a 1.0s timer;
> AI/spider-climb/anim-state run on a 10 Hz timer. Behavior decisions are
> intended to move to a StateTree (`ST_Mob_Behavior`) via an AIController.

- **Mob Types**: `RockElemental`, `EyeElemental`, `Spider`, `Creeper`, `WeepingAngel`.
- **Elemental replacements**: `RockElemental` (value 0) replaces the Zombie and `EyeElemental`
  (value 1) replaces the Skeleton; numeric enum values are preserved for existing records.
- **GAS**: implements `IAbilitySystemInterface`; owns an `AbilitySystemComponent` and the shared
  `UCharacterAttributeSet`. `FMobDefinition` seeds health, stamina, armor, attack power, and move
  speed. Damage/healing use the instant GAS effects; sunlight, burning, and poison use periodic
  effects. `ApplyMobDamage(Damage, Source, bIgnoreArmor)` is the single damage entry point.
- **Combat**: non-lethal damage applies knockback (`LastKnockbackVelocity`, 400 cm/s horizontal +
  200 cm/s vertical) and records the attacker in `FMobMemoryBank`, so the mob retaliates. Melee
  attacks damage the player and knock them back; the Eye Elemental laser applies damage in ticks
  at range. Spiders apply a 4 s poison (1 damage/s, cannot kill).
- **Grounding**: the skeletal mesh pivot is at the feet, so the mesh is offset to
  `-CapsuleHalfHeight` (including component scale) in the constructor, `BeginPlay`, and
  `InitializeMob`. The spawner only uses chunks with `EntityTicking | CollisionActive`, requires a
  real floor trace, places the capsule bottom 2 cm above the surface, and compensates when
  `InitializeMob` resizes the capsule (spider). This prevents floating or falling through unloaded
  collision. Mobs that end up far below the predicted surface are removed.
- **Movement**: `bRunPhysicsWithNoController = true` is enforced in the constructor and BeginPlay,
  so `AddMovementInput`, wandering, chase, and `LaunchCharacter` knockback simulate even when a
  runtime-spawned mob has no controller. The spawner also calls `SpawnDefaultController()` for
  normal mobs so AI perception works; the Angel keeps its custom controller-free behavior.
- **Despawn**: natural mobs farther than `SoftDespawnDistance` (3200 cm) with no target accumulate
  `NoActionTime`; after `SoftDespawnTime` (30 s) plus `EntityId % 20` seconds they are removed
  without loot/XP. `bPersistent` POI/boss/Angel mobs never soft-despawn and the flag round-trips
  through `FEntityRecord`. The spawner still hard-despawns beyond 128 blocks.
- **Key Functions**:
  - `static void GetMobTexturePaths(EMobType InType, FString& OutBaseColor, FString& OutNormal, FString& OutSpecular)`: Returns Patrix entity PBR texture paths.
- **Navigation**: `Private/Navigation/VoxelPathfinder.cpp` provides bounded A* over floor voxels
  with step-up 1, drop 3, diagonal corner checks, and partial paths. `ProcessChase` repaths every
  0.45 s / 2 blocks, follows waypoints, jumps step-ups, and clears a stuck path after 0.8 s.
  GDD: `design/gdd/mob-navigation.md`.
- **Decision**: `FMobGoalScheduler` selects the highest-priority valid goal (Idle 0, Wander 10,
  Chase 50, Attack 80, Flee 90, Explode 100). `FMobMemoryBank` keeps a 5 s target memory and
  last-seen location. Perception refreshes are staggered every 0.2 s.
  GDD: `design/gdd/mob-ai.md`.
- **Key Behaviors**:
  - **Sunlight Burning**: `bBurnsInSunlight` mobs receive a GAS burning DOT while exposed to open
    sky during daytime; the effect is removed when they enter shade, rain, or night. Burning
    bypasses armor.
  - **Spider Wall Climbing**: Raycasts ahead; when obstructed by vertical blocks, applies upward vertical climbing velocity.
  - **Creeper Detonation**: Activates 1.5s fuse timer near player, detonates with radial damage and a 3-block crater voxel break.
  - **Death & Drops**: Releases loot items from `FMobDropEntry` tables and spawns `AXPOrbPickup` physical actors.

---

### 12. `AXPOrbPickup` (`AActor`)
Physical experience orb in the world.

- **Visuals**: Procedural diamond octahedron mesh with glowing green-yellow vertex colors.
- **Dynamics**: Physics parabolic bounce, idle rotational bobbing, and player magnet attraction within 3.5m.
- **Interaction**: Deposits experience into `UPlayerVitalSystem` on contact.

---

### 13. PBR Master Material (`M_Global`)
Unified terrain shader sampling 32×32 texture arrays via `UV0` (face coordinates) and `UV1.X` (slice index):
- **`Textures_Array`** (TextureSampleParameter2DArray): Base Color.
- **`Normals_Array`** (TextureSampleParameter2DArray, Sampler: Normal): Tangent-space normals.
- **`Specular_Array`** (TextureSampleParameter2DArray, Sampler: Linear Color):
  - Red Channel (Smoothness) $\rightarrow$ `OneMinus` $\rightarrow$ Roughness.
  - Green Channel (Reflectance) $\rightarrow$ Metallic.
  - Alpha Channel $\rightarrow$ Multiply with Base Color $\rightarrow$ Emissive.

#### Vertex attribute contract (mesh $\rightarrow$ material)

| Attribute | Channel | Meaning |
|---|---|---|
| `UV0.XY` | – | Face UVs (0..1), rotated per block and phase-shifted on isotropic tops |
| `UV1.X` | – | Primary `Texture2DArray` slice index |
| `UV1.Y` | – | Secondary (neighbouring biome) slice index |
| `VertexColor.R` | R | Slice index (legacy path, mirrors `UV1.X`) |
| `VertexColor.G` | G | Tiling-breakup mask (`1` = natural terrain, `0` = constructed blocks) |
| `VertexColor.B` | B | Biome blend weight `0..0.5`, interpolated per face corner |

#### Biome cross-fade

`M_Global` adds a second pair of array samples (`Base_Color_Blend`, `Normals_Blend`) whose slice comes from `UV1.Y`:

```
ComponentMask(G) of UV1 --> AppendVector(UV0, UV1.G) --> Base_Color_Blend / Normals_Blend
Primary BaseColor chain --Lerp(A)--> LinearInterpolate_2 --> BaseColor
Base_Color_Blend --------Lerp(B)-->            ^ (Alpha = VertexColor.B)
Primary normal chain -----Lerp(A)--> LinearInterpolate_3 --> FlattenNormal.Normal
Normals_Blend -----------Lerp(B)-->            ^ (Alpha = VertexColor.B)
```

- Blocks outside the natural surface set (Grass / Dirt / Sand / Stone) write `UV1.Y = UV1.X` and `VertexColor.B = 0`, so the extra samples resolve to the primary slice and the lerp is a no-op.
- The weight is capped at `0.5`, so a block's own texture always stays dominant and the transition is symmetric on both sides of a border.
- All six faces blend, not just tops: the target material's texture is looked up per face, so cliffs and terrain steps fade vertically as well.
- Driven by `AWorldGenerator::GetSurfaceMaterialWeightGrid()` (chunk-wide, field samples shared, one-cell apron) and sampled per face corner in `AChunkActor::GenerateMeshData()`.
- **Surface-only.** The fade is gated to each column's top four blocks (`Z + 3 >= ColumnTopZ`), so cave walls, cliff faces and deep stone keep their own material instead of fading halfway toward grass.
- **8-bit vertex colour is sRGB-decoded.** Both `CreateMeshSection_LinearColor` calls pass `bSRGBConversion = true`. The material's `VertexColor` node decodes the stored byte as sRGB; with the default (`false`) a linear `0.5` weight reaches the shader as `sRGBToLinear(0.5) ≈ 0.21`. That turns the whole fade into `pow(weight, 2.2)`: the border collapses into a hard step and only `1.0` reads as a full blend.

**Alignment rule (important).** The 50% point of the fade is derived from the *signed distance to the exact thresholds* `GetBiomeAt()` uses (`Temp > 0.60`, `Moisture < 0.40`, `Continental > 0.35`), and both paths sample the same `SampleBiomeFields()`. The block ID flips exactly on those contours, so both sides of a border meet at `0.5` and the seam is continuous. Applying a warp/jitter to the fade fields *only* slides the fade off the flip line and reintroduces a hard edge — that was the original bug. A flat `0.75`-block plateau guarantees the shared corner between two differently-classified blocks lands on `0.5`.

**Width in blocks.** The signed distance is divided by the local field gradient (central differences on the apron), giving `BlocksToBorder`, and the fade runs `SmoothStep(0.75, 0.75 + BiomeBlendWidth, BlocksToBorder)`. Measuring in blocks keeps the transition the same physical width everywhere; in field units it stretched to 30–40 blocks on flat ground and shrank to ~2 blocks on steep slopes.

**Per-material membership.** Each field yields a 0..1 membership value: `0.5` exactly on the contour, `1` well inside the region and `0` well outside. The three material weights are then `Sand = S*(1-R)`, `Stone = R*(1-S)`, `Grass = (1-S)*(1-R)` (normalized). A fade must not cap the *dominant* material at 0.5 — doing so leaves the whole region as a permanent 50/50 wash and turns the fade's outer edge into the visible "line".

**Organic shape.** `SampleBiomeFields()` warps the field coordinates by `BiomeBlendWarp` (two octaves) and adds `BiomeBlendNoise` field jitter. Because the hard biome lookup goes through the same sample, the *block-level* border meanders organically instead of following the raw noise contour.

**Terrain height.** `GetTerrainHeight(..., DesertBlend)` ramps the desert flattening with `GetDesertBlendAt()` instead of switching on the discrete biome, so a desert no longer meets its neighbours with a cliff. That ramp is in field units (`BiomeHeightRamp`), since it shapes the terrain rather than the texture.

#### Tiling-grid dithering

`AChunkActor::bStochasticTopUVs` gives every isotropic top face a deterministic per-block UV phase offset (derived from the block's world position). The UVs are intentionally left outside `[0,1]` so the sampler's Wrap mode tiles them; applying `Frac` would collapse the quad onto a single texel.

Tunables (`AWorldGenerator`): `BiomeBlendWidth` (fade half-width in **blocks**, default 4), `BiomeBlendNoise` (border interlock), `BiomeBlendWarp` (large-scale meander, blocks), `BiomeBlendStrength` (0 disables), `BiomeHeightRamp` (desert height-ramp half-width, field units).

---

### 14. `ABlockCrackActor` (`AActor`)

Vanilla-style progressive crack overlay. While a block is being mined, one of the ten
`destroy_stage_0..9` textures is drawn over its faces so the player sees the damage
accumulate. It is **not** part of `AChaosBlockDestructionActor` (§5): the two systems share
no code and the `destroy_stage_*` textures are used here only.

**Progress source.** The actor holds no timer and no `Tick`. Blueprint owns mining state, so
`BP_HorrorCharacter` computes the ratio and pushes it:

```
Progress01 = BreakTime / AWorldGenerator::GetBlockBreakTimeAtVoxel(LastTargetedBlockVoxel, Current_Mining_Force)
```

`GetBlockBreakTimeAtVoxel` reuses the break test's own formula (`UBaublesSystem::GetBestMiningForce`
→ `GetToolMiningForce` → `UMiningQueueSystem::CalculateBreakTime` over the `Durability` column),
so stage 9 lands on the same frame as the break instead of one frame later. Wiring and rationale
are recorded in ADR-0003.

- **Stage selection**: `GetStageFromProgress(Progress)` = `FloorToInt(Clamp(Progress, 0, 1) * 10)`,
  clamped to `[0, 9]`. Texture parameter writes happen only when the index changes, so a
  mining tick that stays in the same stage costs nothing.
- **Geometry** (`UProceduralMeshComponent`, root, collision disabled, shadows off):
  - Cube blocks: six per-face quads with 0..1 UVs, pushed `0.75 UU` outward along each face
    normal to win the depth test against the chunk surface without z-fighting. All six faces are
    generated; hidden faces are not culled because the overlay is a separate actor.
  - Torches: two crossed vertical diagonal planes mirroring `AChunkActor::AddTorchMesh`, each
    double-sided and offset `0.75 UU` along both normal directions. Local Z spans
    `-0.5·S .. +0.3·S` and X/Y `±0.35·S`, so the overlay follows the torch shape instead of
    drawing a cube around it.
  - Actor location is the block centre: `(Voxel + 0.5) × BlockScale`, identical to the conversion
    `AChunkActor` uses when it builds chunk meshes.
- **Material**: a dynamic instance of `M_BlockCrack` (Masked / Unlit / TwoSided).
  `OpacityMask = CrackTex.A`, `Emissive = CrackTex.RGB × 0.55`, `OpacityMaskClipValue = 0.15`.
  The mask must come from the **alpha** channel: the source PNGs are near-greyscale in RGB
  (measured max 126/162/176 for stages 1/4/9) while alpha is exactly 0 or 255 with a mean of
  23.9/83.7/195.2. Deriving the mask from luminance — or from `OneMinus` — inverts the overlay.
- **Lifecycle**:
  - First mining tick → `AWorldGenerator::UpdateCrackMining` spawns the overlay.
  - `IA_Break.Canceled|Completed` → `Clear and Invalidate Timer by Handle` →
    `ClearCrackMining()` → every overlay destroyed. (`Event ResetBreakEvent` in
    `BP_HorrorCharacter` is dead code — it is never invoked.)
  - `BreakBlockAtVoxel` destroys the overlay of the voxel it turns to air, then the next mining
    tick re-targets the block below.
  - `UpdateCrackMining` with an invalid voxel, air, or **Bedrock** destroys the overlay at that
    spot instead of drawing on it.
  - Overlays are keyed **per voxel** in `BlockCrackOverlays` (`TMap<FIntVector, TWeakObjectPtr<ABlockCrackActor>>`),
    but only one may be alive: every `UpdateCrackMining` first destroys the overlays of all other
    voxels (`ShouldKeepCrackOverlay`). Changing target without releasing therefore moves the overlay
    instead of stacking a second one.
  - `OnCrackStageChanged(VoxelCoord, Stage)` is broadcast only on a stage transition, so HUD or
    debug consumers do not need to poll.
- **Tunables**:
  - `StageTextures[0..9]` — resolved in the constructor from
    `/Game/Patrix_Texture_Pack/textures/block/destroy_stage_<n>`; no other system hard-references them.
  - `CrackMaterialTemplate` — `M_BlockCrack`, overridden per instance.
  - Geometry offset — `const float Epsilon = 0.75f` in both mesh builders (compile-time, not a
    property). Raise it if z-fighting appears at extreme view distances.
  - `CurrentStage`, `VoxelCoord`, `BlockID` are `BlueprintReadOnly` for HUD/debug consumers.

### 15. World save (`LamplighterSave`, `AWorldGenerator`, `UPlayerVitalSystem`)

Versioned, atomic persistence of the state that is not chunks or entity records.

- **Files**: `Saved/SaveGames/World_<seed>/World.dat` (world/player/time/weather/quick slots,
  POIs, batteries, furnace), `Entities.dat` (mob records), `Chunk_<x>_<y>.dat` (modified chunk
  deltas).
- **Format**: magic `LAMP`, version `7` (versions 1–6 still readable), bounded UTF-8 world name,
  seed, player transform, health/stamina/armor/XP/level/tool tier, time/day/weather, 9 quick
  slots, POI instances with looted ids and container states, battery voxel/charge table, the v6
  global item furnace and the v7 per-voxel furnace records. All values are clamped and every
  table is size-checked before allocation.
- **Atomic write**: encode to `World.dat.tmp`, then `Move` over `World.dat`. A truncated or
  corrupt file is rejected as a whole; the game logs the reason and starts a fresh world.
- **Restore**: `AWorldGenerator::LoadWorldState` applies time/weather/quick slots and restores
  the POI instances, batteries, the v6 global furnace and the v7 per-voxel furnace map
  immediately, and defers the player transform/vitals to the first tick with a valid pawn, after
  GAS is initialized. `UPlayerVitalSystem::RestoreSaveState` clamps health to `[1, MaxHealth]`.
- **EndPlay**: if the pawn is already destroyed, the last captured/loaded player snapshot is
  preserved instead of writing an empty player record.
- **Continue**: `LamplighterSave::FindLatestWorldDirectory` selects the newest valid world
  (World.dat timestamp, then directory timestamp); `ReadWorldSummary` supplies the authored
  name and seed.
- **New world**: without `World.dat`, quick slots are cleared instead of inheriting the static
  array from a previous world.
- **Tests**: `Lamplighter.Save.WorldStateRoundTrip` (including POIs, container states, batteries,
  the v6 furnace and the v7 per-voxel furnace), `Lamplighter.Save.CorruptFileFallsBack`,
  `Lamplighter.Save.LatestWorldSelection`, plus the PIE resume evidence in
  `production/evidence/save-01-pie-2026-12-12.md` and the furnace restore evidence
  `production/evidence/craft-02-furnace-save-2026-12-12.md` /
  `production/evidence/craft-02b-per-voxel-furnaces-2026-12-13.md`.
- **ADR**: `Docs/architecture/adr-0026-world-save-v2.md`,
  `Docs/architecture/adr-0044-per-voxel-furnaces.md`.
- **Not yet saved**: active gameplay effects (COMBAT-04).

### 16. Crafting and furnace (`UCraftingSmeltingSystem`)

- **Furnace slots**: Input, Fuel, Output, each capped at 64. `LoadFurnaceInput` rejects
  non-smeltable items and mixed stacks; `LoadFurnaceFuel` rejects non-fuels.
- **Time gate**: `TickFurnace` advances burn and cook progress only while a cookable input and
  output room exist. One fuel unit is consumed when the burn timer restarts; partial burn time
  carries over between items. A full output slot pauses the furnace without spending fuel.
- **Cook time**: 8.0 s per item. Fuels: Coal Ore (27) 80 s, Wood Log (5) 15 s, Wood Planks (6)
  10 s. Fuel block 16 is the Furnace and is **not** fuel.
- **Recipes (block proxies until ITEM-01)**: Iron Ore 7 → Iron Block 8, Gold Ore 9 → Gold
  Block 10, Wood Log 5 → Coal Ore 27 (charcoal proxy), Sand 18 → Glass 21, Cobblestone 3 →
  Stone 4. Ingots and charcoal do not exist as items yet; the block proxies are deliberate and
  documented in `design/gdd/crafting-smelting.md`.
- **Legacy one-shot**: `SmeltItem` validates the recipe, bills one cook time against the burn
  timer, and does not touch the slots. New UI should drive the slot-based furnace.
- **Not implemented**: 3×3 grid recipes, sticks/ingots, per-furnace persistent state, and
  data-driven recipe assets (`CRAFT-01`/`CRAFT-02`, blocked on ITEM-01).
- **Tests**: `Lamplighter.Crafting.RecipeAndFuelTable`,
  `Lamplighter.Crafting.FurnaceTimeGate`, `Lamplighter.Crafting.FurnacePausesWhenOutputFull`,
  `Lamplighter.Crafting.FurnaceCarriesPartialBurn`.

### 17. POIs and Angel nests (`UPOIWorldSubsystem`, `LamplighterPOI`)

- **Region grid**: one candidate per 1024×1024 region, jittered ±192 blocks; chapel footprint
  32×32, so it never crosses a region boundary. Chapel weight: Plains 5%, Forest 10%,
  Horror Forest 30%.
- **Layout**: `LamplighterPOI::BuildLayout` is a pure value builder (seed + height/biome
  samplers). It produces the pad, nave walls, spire, crypt, containers and two Angel anchors.
  Placement rejects a corner slope > 3, insufficient crypt depth, or an over-height landmark.
- **Stamping**: `AWorldGenerator::StampPOIInChunk` flattens the pad, feathers 3 blocks, clears
  above it, and writes only intersecting layout blocks. It runs before `LoadChunkDelta`, so
  player edits always win. Far chunks are rejected from the candidate before building the list.
- **Records/index**: `FPOIInstance` stores region, type, pad, nest id/remaining/spawn/cleared,
  anchors, discovery, and looted container ids. `UPOIWorldSubsystem` indexes instances by every
  chunk the pad touches and exposes `GetPOIAtLocation`, `GetInstanceCountInChunk`,
  `GetAllPOIs` (and `AWorldGenerator::GetPOIs` to Blueprint/Python).
- **Nest**: a chapel has 2 anchors and starts at 2 Angels. When the anchor chunks are
  entity-ticking, the subsystem spawns one Angel per anchor through `UMobSpawnerSystem`, tags
  them with `NestId`/`POIRegion`, and counts live records. A death lowers
  `AngelNestRemaining`; zero clears the nest permanently.
- **Record v2**: `FEntityRecord` carries `NestId` and `POIRegion`; `Entities.dat` is version 2
  and still reads version 1 (empty membership).
- **Debug**: `bForceChapelPOI` bypasses the biome roll for PIE/content review but still applies
  the terrain constraints.
- **Tests**: `Lamplighter.POI.LayoutDeterministic`, `Lamplighter.POI.RejectsSteepTerrain`,
  `Lamplighter.POI.ChunkIndex`; PIE evidence in
  `production/evidence/poi-02-spwn-02-pie-2026-12-12.md`.
- **ADR**: `Docs/architecture/adr-0027-region-poi-chapel.md`.
- **Not yet implemented**: other POI families, looted-container gameplay, full convergence.

### 18. Typed damage and convergence (`FDamageContext`, `LamplighterConvergence`)

- **Damage context**: `EDamageType` + `FDamageContext` (amount, type, instigator, source, hit
  normal, armor override, can-kill, cue tag). `ApplyDamage`/`ApplyMobDamage` remain as
  `Generic` compatibility wrappers; `ApplyDamageContext`/`ApplyMobDamageContext` are the
  authoritative evaluators.
- **Armor table**: `Generic`, `Melee`, `Projectile`, `Explosion`, `Contact`, `Magic` use the
  armor formula; `Fire`, `Fall`, `Poison`, `Drowning` bypass it.
- **Lethality**: `Poison` and `Drowning` floor the target at 1 HP; every other type can kill.
- **Call sites**: player melee = Melee; mob projectile = Projectile; creeper = Explosion; eye
  beam = Magic; mob melee = Melee; sunlight = Fire.
- **Convergence v1**: on the day→night transition, `UPOIWorldSubsystem` spawns
  `clamp(1 + DayCount/3, 1, 6)` non-persistent Angels tagged `Convergence` at 36–80 blocks on a
  dark, valid floor in an entity-ticking chunk. They count themselves across reloads by tag.
- **Tests**: `Lamplighter.Combat.DamageTypeRules`, `Lamplighter.Combat.PlayerDamageContext`,
  `Lamplighter.AI.ConvergenceStrength`; PIE evidence in
  `production/evidence/ai-02-convergence-2026-12-12.md`.
- **ADR**: `Docs/architecture/adr-0028-typed-damage.md`.
- **Not yet implemented**: generic status effects (`COMBAT-04`), hit VFX/SFX (`COMBAT-06`),
  multi-nest convergence (`AI-02b`).

### 19. Combat feedback UI (`UCombatFeedbackWidget`, `AGameplayPlayerController`)

- **Creation**: `AGameplayPlayerController::BeginPlay` creates the native widget and adds it at
  Z-order 10000, above the Blueprint HUD, horror overlay, pause and settings widgets. The
  full-screen slot comes from `AddToViewport`; do not call `SetPositionInViewport` or
  `SetDesiredSizeInViewport` afterwards, because in UE 5.8 those calls replace the managed slot
  with an auto-sized one and collapse the overlay into the top-left corner.
- **Binding**: `BindToVitals` subscribes to `UPlayerVitalSystem::OnHealthChanged` and
  `OnPlayerDied`. A 0.5 s retry timer plus a `NativeTick` self-heal cover both creation orders
  (widget before possession, or the reverse).
- **Damage flash**: full-screen rust border; `DamageFlash = clamp(DamageAmount / 6, 0.18, 0.72)`,
  decaying over 1.2 s. At or below 25% health the overlay pulses at 0.07–0.12 opacity; the pulse
  is suppressed while dead.
- **Death panel**: full-screen 88% void border with `SIGNAL LOST`, `YOU DIED`, and
  `Respawning...` (or `The dark keeps you.` when `bAutoRespawn` is false). `OnPlayerDied` shows
  it; a positive health change hides it.
- **Rules**: the UI owns no gameplay state. It reads vitals and sends no intent back. The widget
  tree is built in C++, so no widget Blueprint is required.
- **Tests/evidence**: full suite 68/68; PIE evidence with screenshots in
  `production/evidence/ui-01-combat-feedback-2026-12-12.md`.
- **Not yet implemented**: final authored hit VFX/SFX (`AUDIO-01`/art pass), HUD restyle and
  accessibility (`UI-01`/`UI-03`).

### 20. Death pipeline (`UDeathPipelineSubsystem`, `FDeathEvent`)

- **Single observation point**: `UDeathPipelineSubsystem` is a world subsystem with a
  Blueprint-assignable `OnDeathEvent` and a native `OnDeathEventNative`. Both carry
  `FDeathEvent` (victim, killer, `EDamageType`, player flag, location, world time).
- **One report per death**: `UPlayerVitalSystem::HandleDeath` and `AMobCharacter::HandleDeath`
  call `ReportDeath` after their own alive→dead transition and guard on `bIsAlive`; a second
  lethal hit cannot duplicate the event.
- **Attribution**: while a GAS damage effect resolves, the player stores a pending
  `FDamageContext` and the mob stores a pending instigator/type; the health-change callback uses
  them when it triggers death. `Kill()` reports `Generic`.
- **Despawn is not death**: `DespawnNaturally` never calls `HandleDeath`, so despawn cannot
  report a death or produce loot/XP. Loot and XP remain in `AMobCharacter::HandleDeath`.
- **Additive**: `OnPlayerDied` and `OnMobDied` remain for existing listeners; the player death
  screen still binds to `OnPlayerDied`, and future kill counters/quests bind to the subsystem.
- **Diagnostics**: `GetDeathCount()` and `AGameplayPlayerController::GetDeathPipeline()`.
- **Tests/evidence**: `Lamplighter.Combat.DeathPipelineMob`,
  `Lamplighter.Combat.DeathPipelinePlayer`; PIE evidence in
  `production/evidence/combat-05-death-pipeline-2026-12-12.md`; full suite 70/70.
- **ADR**: `Docs/architecture/adr-0029-death-pipeline.md`.
- **Not yet implemented**: persisted kill statistics and kill-feed UI.

### 21. Combat cues (`LamplighterCombat::MakeCueSpec`, `UCombatCueSubsystem`, `UCombatCameraShake`)

- **Rules**: `FCombatCueSpec` maps `EDamageType` (plus a lethal modifier) to colour, camera-shake
  scale, light radius/intensity, impact scale and procedural sound volume/pitch. `MakeCueSpec`
  is the only place a damage type is translated into presentation values.
- **World cue**: `UCombatCueSubsystem` spawns a 0.2 s `AHitCueActor` (point light + emissive
  core, no collision/shadows) and a synthesised 0.16 s thump. It is cosmetic and no-ops on
  dedicated servers. No Niagara or sound asset is required in v1.
- **Camera**: `UCombatCameraShake` is a native `ULegacyCameraShake`. `AGameplayPlayerController`
  starts it on `OnPlayerDamaged`, multiplied by `UGameSettingsSubsystem::GetCameraShake()`.
- **UI**: `UCombatFeedbackWidget` binds `OnPlayerDamaged` for the type-coloured vignette and
  `OnPlayerMeleeHit` for the 0.28 s hit marker. Gameplay never calls the widget.
- **Events**: `UPlayerVitalSystem::OnPlayerDamaged` and `OnPlayerMeleeHit`; the world cue is
  requested by the vitals component, camera/UI stay local-player concerns.
- **Tests/evidence**: `Lamplighter.Combat.CueRules`, `.ImpactCueSpawnsActor`,
  `.HitMarkerEvent`; PIE evidence with fire/poison captures in
  `production/evidence/combat-06-cues-2026-12-12.md`; full suite 73/73.
- **ADR**: `Docs/architecture/adr-0030-combat-cues.md`.
- **Not yet implemented**: final authored VFX/SFX (`AUDIO-01`/art), replication/pooling, a
  dedicated respawn cue.

### 22. Light and power v1 (`Generator`, `Electric_Lamp`, `LamplighterPower`)

- **Blocks**: `Generator` (28, iron casing + furnace front), `Electric_Lamp` (29, sodium/gold) and
  `Battery` (30, iron casing for now) are solid voxel blocks using the existing placement and
  chunk-save paths. Fallback textures and quick-slot names are set until authored Block_DataTable
  rows exist.
- **Generator**: one active generator in v1 (the last placed). It consumes one Coal Ore block in
  its 3×3×3 neighbourhood whenever `GeneratorBurnRemaining` reaches 0; a coal block burns for
  `GeneratorBurnSeconds` (80 s). The coal removal is silent (no drops, debris or noise) and is
  saved with the chunk. The burn timer itself is transient and restarts from remaining coal after
  a reload.
- **Power field**: a lamp is powered when within `PowerFieldRadius` (8) Chebyshev blocks of the
  active generator, **or** within `BatteryPowerRadius` (8) of a charged battery.
- **Battery (LIGHT-02a)**: capacity 600 EU, charges at up to 5 EU/s while generator-reachable,
  delivers at most 3 EU/s while the generator is offline. Battery positions come from the
  worker-extracted light-source list; charges are saved in `World.dat` v4.
- **Cables (LIGHT-02b)**: Cable block 31. `FloodPoweredCables` floods 6-neighbour cable blocks
  from the active generator and charged batteries; lamps adjacent to a powered cable are powered.
  `RebuildPowerNetwork` runs around `TickBatteries`.
- **EU accounting and shedding (LIGHT-02e)**: 1 EU = one lamp for one second. Lamps draw
  `LampDrawEUPerSecond` (1); the active generator supplies `GeneratorOutputEUPerSecond` (5); a
  battery delivers at most `BatteryDischargeLimitEUPerSecond` (3). Lamps are allocated in voxel
  order: generator first (field or generator cable flood), then batteries by descending charge
  (voxel tie-break). Lamps beyond the combined budget go to `ShedLamps` and contribute no light.
  Generator surplus charges generator-reachable batteries evenly (≤5 EU/s each). Standalone
  reports: generator on 1 lamp → `loadEU=1.0 surplusEU=4.0`; 5 lamps → `loadEU=5.0 poweredLamps=5`;
  generator off with 5 lamps → `poweredLamps=3 shedLamps=2 dischargeEU=3.0`.
- **Battery persistence (LIGHT-02c)**: `World.dat` v4 adds `FSavedBattery` voxel+charge entries;
  v1–v3 still load with an empty battery list. Charges are clamped to capacity and pruned when the
  battery block disappears. The scalar is EU 1:1, so v4 stays valid after LIGHT-02e.
- **Charge indicator (LIGHT-02d)**: a charged battery acquires a dim cyan pooled point light above
  it; the light appears/disappears on 0↔positive charge transitions via `RefreshLightSources`.
- **Gameplay light**: `GetPowerLightAt` returns `max(0, 15 - distance)` within 8 blocks;
  `VoxelLightQuery::CalculateLightLevel` takes the max of sky, torch and powered-lamp light, so
  mob spawning and the Angel darkness gate respect lamps. An unpowered lamp contributes 0.
- **Rendering**: `AChunkActor` acquires a pool light for each powered lamp, brighter/wider than a
  torch, and lifts it above the solid lamp block so the block cannot occlude its own pool. The
  pool remains capped at 16 shadowless lights.
- **Acquisition**: the generator, electric lamp, battery and cable are craftable at the ÉTABLI
  (CRAFT-01h): furnace 8 cobblestone; generator 8 iron around a furnace; lamp 4 iron around glass;
  battery 4 iron corners + coal; cable 1 iron → 6. `GivePowerKit` and `mdw.Power.GiveKit` remain
  debug shortcuts.
- **Tests/evidence**: `Lamplighter.Power.Rules` (generator fuel, battery charge/discharge, EU
  allocation/shedding); PIE evidence for the lamp in
  `production/evidence/light-01-powered-lamp-2026-12-12.md`; battery evidence
  `production/evidence/light-02a-battery-2026-12-12.md`; shedding/priority evidence
  `production/evidence/light-02e-eu-shedding-2026-12-12.md`; suite **98/98**.
- **ADR**: `Docs/architecture/adr-0031-light-power-v1.md`,
  `Docs/architecture/adr-0041-light-eu-shedding.md`.
- **Not yet implemented**: per-circuit meters/priority groups, multiple active generators,
  crafted acquisition, authored art/data rows.

### 23. Heightmaps (VOX-02)

- **Data**: `AChunkActor::HeightMap` stores the highest **solid** block Z per 16×16 column.
  `FBlockHelpers::IsNonSolidBlock` (torch, future seeds/flowers) never raises it.
- **Maintenance**: `SetBlock` and `SetBlockWithMeta` update the affected column incrementally:
  a solid placed above the current top raises it; a removal at/above the top scans down to the
  next solid. `ApplyPendingData` rebuilds the whole map from generated data with the same rule.
- **Queries**: `AChunkActor::GetHeightAt(X,Y)` returns the local column height or -1;
  `AWorldGenerator::GetHeightAtVoxel(X,Y)` resolves the chunk column and returns -1 when the
  chunk is not loaded.
- **Spawner**: `UMobSpawnerSystem::FindSpawnSurfaceZ` starts its downward scan at the heightmap
  value instead of `ChunkHeight - 1`, while keeping the spawnable-floor and two-air-block checks
  and the physical floor trace.
- **Tests/evidence**: `Lamplighter.Voxel.HeightMap`; PIE evidence in
  `production/evidence/vox-02-heightmap-2026-12-12.md`; suite 75/75.
- **Reference**: ADR-0011 (data-oriented chunk store); no new ADR.
- **Not yet implemented**: persisted heightmaps (rebuilt from blocks on load), the legacy
  `FChunkData::RebuildHeightMap` alignment, and the 192-height migration (`VOX-06`).

### 24. POI container loot (LOOT-02)

- **Authoring**: each chapel barrel has an `FPOIContainerSpec` in the pure layout (id, world
  voxel, `FPOIItemStack` contents): Reliquary (Diamond Ore 1, Diamond Block 2), CandleCache
  (Torch 6), VestryDesk (Iron Ore 1), Journal (evidence, no blocks).
- **Interaction**: `AWorldGenerator::InteractWithTargetBlock` handles Barrel (20), asks
  `UPOIWorldSubsystem::GetContainerContentsAtVoxel` for the authored contents and opens the native
  `UContainerWidget`; **TOUT PRENDRE** calls `AWorldGenerator::LootPOIContainerAtVoxel` (the
  existing one-time loot + `OnPOIContainerLooted`). Headless paths without a panel still loot
  immediately.
- **Panel (ITEM-02d/e)**: kicker CHAPELLE ABANDONNÉE, title from the container id (RELIQUAIRE,
  CACHE DE BOUGIES, BUREAU DE LA SACRISTIE, JOURNAL), one row per stack with block icon, registry
  name, count and a **PRENDRE** button; TOUT PRENDRE/FERMER. Evidence containers show PREUVE —
  10 XP.
- **Delivery**: stacks go to the existing quick slots; overflow spawns `ABlockItemPickup` at the
  container. Evidence containers without block contents grant 10 XP.
- **Persistence**: `FPOIInstance::LootedContainers` + `FPOIInstance::ContainerStates` (remaining
  stacks) are saved; the state is initialised from the authored layout on first open and the
  container becomes looted when the last stack is taken. `World.dat` v5 carries the states;
  v1–v4 load with defaults.
- **Tests/evidence**: `Lamplighter.POI.ContainerLookup`; PIE evidence
  `production/evidence/loot-01-container-2026-12-12.md`; panel screenshot
  `production/evidence/container-panel.png`; suite **98/98**.
- **ADR**: `Docs/architecture/adr-0032-poi-container-loot.md`.
- **Not yet implemented**: per-stack take/leave and remaining-contents persistence, containers
  beyond the chapel, item view model/drag-drop, readable notes, opened-container visual.

### 25. Inventory and threat UI (UI-02a/UI-01c)

- **Panel**: `UInventoryWidget` is a native C++ panel created by `AGameplayPlayerController`
  (Tab). It replaces the old 36-slot placeholder with the nine slots the game actually has.
- **View model**: `RefreshFromInventory` reads `UQuickSlotsInventorySystem::GetAllQuickSlots`
  and the owning pawn's `UPlayerVitalSystem`; it owns no items, vitals or selection. It refreshes
  on open and every 0.25 s while visible. The world is not paused.
- **Slots (UI-01c/d/e)**: each slot is a `UInventorySlotWidget` with the registry icon, count and key
  number, a sodium ring on the selected slot, the selected item name and a text state summary
  (HP/stamina/armor/XP). Left-drag moves to an empty slot, merges the same item up to 64, or swaps
  two stacks. Right-click with an empty hand picks up half the stack onto the cursor; while held,
  left-click places everything and right-click places one, with an icon/count ghost following the
  cursor. Closing the panel returns the held stack to the quick slots (overflow becomes a pickup).
  Clicking a slot with an empty hand selects that quick slot by calling the HUD's `SelectedSlotID`
  event. The panel refreshes in place without rebuilding widgets while dragging.
- **Hand crafting (CRAFT-01e/g)**: the inventory includes an **ÉTABLI PORTATIF · 2×2** section with
  four hand cells, a live output preview and FABRIQUER. The 2×2 maps to 9-grid cells 0,1,3,4 and
  uses `ECraftStation::Hand`; right-click/held-stack gestures feed it, FABRIQUER consumes one unit
  per matched cell and grants the output. A shared `URecipeBookWidget` lists hand recipes
  (craftable-first, TOUT/FABRICABLES); clicking a row auto-fills the 2×2 from the quick slots.
  Closing returns the grid to the quick slots.
- **Threat rim**: pure `LamplighterUI::IsThreatInRange` (<15 blocks) and `ComputeThreatPulse`
  (0.8 Hz); the panel finds the nearest alive `WeepingAngel` and maps the pulse to a 6 px
  0.08–0.20 alpha rim. No icon, arrow, number or text.
- **HUD rule**: no health/stamina bars; the damage vignette (UI-01a) is the health presentation.
- **Tests/evidence**: `Lamplighter.UI.ThreatRules`, `Lamplighter.Items.QuickSlotRemoval`; PIE
  evidence in `production/evidence/ui-02-inventory-2026-12-12.md`; real Win32 drag/swap and
  right-click split in `production/evidence/ui-01c-inventory-drag-2026-12-13.md`
  (`inventory-drag-before/after.png`); held half-stack pick/place cycle in
  `production/evidence/ui-01d-held-half-2026-12-13.md` (`inventory-held-before/after.png`);
  click-to-select and the placement-widget fix in
  `production/evidence/ui-01e-click-select-2026-12-13.md` (`inventory-select-before/after.png`);
  the 2×2 hand-crafting grid in `production/evidence/craft-01e-hand-2x2-2026-12-13.md`
  (`inventory-craft-before/grid/after.png`); suite **101/101**.
- **ADR**: `Docs/architecture/adr-0033-inventory-ui-v1.md`.
- **Not yet implemented**: crafting tab, ITEM-01/ITEM-02 view model, audio/desaturation threat
  cues, HUD restyle of the legacy Blueprint bar.

### 26. Voxel chunk snapshots (VOX-03a)

- **Value type**: `FVoxelChunkSnapshot` is a plain copy of one chunk's blocks, heightmap,
  metadata, coord/height/scale, modification flag and `DataRevision`. It holds no UObject and is
  safe to hand to a worker.
- **Revisioning**: `AChunkActor::DataRevision` increases on every authoritative write
  (`SetBlock`, `SetBlockWithMeta`, `ApplyPendingData`). `CaptureSnapshot` records it;
  `ApplySnapshot` rejects a snapshot whose revision is older than the live chunk and clears any
  pending generation buffer on a successful publish.
- **Immutability test**: mutating the source chunk after `CaptureSnapshot` does not change the
  snapshot; applying it to a fresh chunk restores blocks/height/revision; a stale snapshot is
  rejected.
- **Tests**: `Lamplighter.Voxel.SnapshotRevision`; suite 78/78.
- **Reference**: ADR-0011/0012. This package establishes the ownership contract; the meshing and
  generation tasks still run on the Game Thread until VOX-03b/04 consume snapshots.
- **Not yet implemented**: worker meshing over snapshots, worker terrain generation, cancellation,
  epoch/revision-aware result queues, benchmark comparison.

### 27. Snapshot mesher and async publication (VOX-03b)

- **Pure mesher**: `FVoxelMesher` consumes `FVoxelChunkSnapshot` only. Texture/transparency/
  isotropy tables, the 18×18 X/Y border and the 17×17 biome blend weights are captured by
  `AChunkActor::BuildMeshSnapshot`. The legacy actor mesher remains the default.
- **Parity**: `Lamplighter.Voxel.MesherParity` compares the legacy and snapshot meshers on a
  synthetic chunk (stone/grass/glass/leaves/torch); vertex, triangle, normal, UV, color and
  tangent buffers must match.
- **Publication**: `ApplyMeshResult` accepts a worker result only when its snapshot
  `DataRevision` equals the live `DataRevision`; stale results are dropped.
- **CVars**: `mdw.Voxel.SnapshotMesher` (sync pure mesher, default 0) and
  `mdw.Voxel.AsyncSnapshotMesh` (worker meshing for newly generated chunks, default 0). The async
  path uses `Async(ThreadPool)` for the prototype and publishes on the Game Thread.
- **PIE**: with the async CVar on, streaming produced no Error lines and rendered correctly at
  ~99–112 FPS; evidence in `production/evidence/vox-03b-async-mesh-2026-12-12.md`.
- **Tests**: `Lamplighter.Voxel.MesherParity`; suite 79/79.
- **Reference**: ADR-0011/0012. Not yet: UE::Tasks, cancellation, priorities, byte budgets,
  player-edit async remesh, VoxelBench before/after, default enablement.

### 28. Streaming performance pass (VOX-03b follow-up)

- **Snapshot cost**: `AChunkActor::BuildMeshSnapshot` memcpy-copies the 16×16 interior per layer
  and samples only the 18×18 X/Y border plus four corners through the world; texture,
  transparency and isotropy tables are cached once in `AWorldGenerator` and copied per snapshot
  (`GetMeshLookupTables`).
- **Neighbour remesh**: `UpdateNeighborChunkMeshes` enqueues (`PendingNeighborRemeshes`,
  deduplicated by coord) instead of meshing inline; `ProcessNeighborRemeshes` drains at most two
  chunks per tick under half `MaxGenerationTimeMs`.
- **Light scan**: `bLightSourcesDirty` skips the 16×16×Height torch/lamp scan on mesh-only
  updates; block writes, `ApplyPendingData` and `RefreshLightSources` force it.
- **Publication**: at most one completed snapshot mesh is applied per frame.
- **Collision**: every chunk cooks collision synchronously on the Game Thread with its mesh.
  Async collision cooking was removed (2026-12-12): it could leave a gap that a moving pawn or
  mob fell through. Re-introducing it requires gating movement on cook completion.
- **Default**: `mdw.Voxel.AsyncSnapshotMesh` is **1**; `0` is the synchronous fallback.
- **Measured**: fixed flying route, same settings, focused PIE. Legacy p95/p99 14.89/31.27 ms,
  4.6 % frames >16.7 ms; async + fixes 10.17/14.90 ms, 0.5 % >16.7 ms. CSV and protocol in
  `production/evidence/vox-03b-streaming-perf-2026-12-12.md`.
- **Remaining**: `GenerateChunkData` is still synchronous on the Game Thread (VOX-04a); the
  worker path still uses `Async(ThreadPool)`; no 15-minute soak yet.

### 29. Spawn gate, loading screen and chunk audit

- **Spawn gate**: `AWorldGenerator` freezes the local pawn before terrain work, generates a 5×5
  spawn area with immediate synchronous collision, then traces down onto `ECC_WorldStatic` and
  steps the capsule up one block at a time until it is free. Input stays locked until
  `IsWorldLoadComplete()`.
- **Loading screen**: `ULoadingScreenManager` keeps the widget visible through `PostLoadMap`
  (re-adding it to the new viewport) and hides it only when the generator reports the full render
  ring loaded. Minimum 1.5 s, fail-open after 30 s. See evidence
  `production/evidence/spawn-loading-safety-2026-12-12.md`.
- **Load completeness**: `IsWorldLoadComplete()` requires spawn ready, every generation/mesh
  queue empty, every active chunk to have generated data and at least one mesh section, and the
  expected number of chunks for `RenderDistance`.
- **Chunk audit**: every 2 s, active chunks not pending generation are checked; missing data is
  regenerated and a missing mesh is rebuilt synchronously. This is the safety net for any future
  async publication gap.
- **Rescue**: a player below the lowest cave layer (`Z < 5 * BlockScale`) is regenerated and
  placed on the surface; mobs below it are removed. Teleports/void falls cannot leave the player
  falling forever.
- **Respawn**: `UPlayerVitalSystem::HandleRespawnTimer` asks
  `AWorldGenerator::PlacePlayerAtSafeLocation()` to generate the death column and place the pawn;
  if that fails, the death screen remains and the attempt retries every 0.5 s.
- **Mobs**: spawning is gated on `IsWorldLoadComplete()`; each spawn requires a real floor trace
  and a mob without one is destroyed. Collision cooking is synchronous, so no collision gap
  follows the spawn.
- **Measured**: menu → game screen visible ~8.7 s, 197/197 chunks with 0 empty meshes; saved
  in-rock position restored to the surface; void drop rescued; respawn safe. Fixed route:
  p50 8.33 ms, p95 17.32, p99 26.03, 5.3 % >16.7 ms (collision cook on the Game Thread).

### 30. Spawn/loading/mob correctness hardening (Phase A)

- **Loading in every path**: `ULoadingScreenManager::BeginWorldLoad` is called by
  `AWorldGenerator::BeginPlay`, so PIE/direct starts show the same screen as menu travel. The
  player is released only on `IsWorldLoadComplete()` or a 20 s timeout; “no loading screen” no
  longer counts as loaded. Load ~9.7 s focused, 197/197 chunks, 0 empty meshes.
- **Mob StateTree**: `AMobAIController` no longer creates an unconfigured `UStateTreeAIComponent`
  (it produced “asset is not set” / “context actor” errors). The native goal scheduler remains
  authoritative; test `Lamplighter.Mobs.ControllerHasNoUnconfiguredStateTree`.
- **Mob placement/controllers**: `PlaceMobOnFloor` snaps the final capsule to the floor and steps
  up until it no longer overlaps geometry; the spawn is rejected otherwise. `EnsureMobControllers`
  scans the world every 2 s and gives every non-custom mob a controller. PIE: 41 mobs, 0
  unpossessed, 0 below the world, positions change over time.
- **Mesh publication**: the chunk audit skips in-flight worker meshes; malformed/expired results
  trigger a synchronous rebuild instead of a silent hole. `GetPendingMeshPublicationCount()`
  diagnoses outstanding jobs.
- **Degenerate triangles**: zero-area triangles are filtered before collision creation;
  `Lamplighter.Voxel.NoDegenerateTriangles` covers both meshers. PIE: 0 Chaos warnings.
- **Evidence**: `production/evidence/phase-a-correctness-2026-12-12.md`; suite **84/84**.

### 31. Height-bounded chunk work

- **Terrain writes**: `FVoxelTerrainGenerator::GenerateChunk` writes only up to `TerrainHeight`;
  the zeroed buffer already holds air above. Terrain averages 76.6 blocks against 192 storage.
- **Snapshot/mesh/light**: `BuildMeshSnapshot` border sampling, legacy/snapshot meshing and
  `UpdateTorchLights` stop at `max(HeightMap) + 2` (torch/plant margin) instead of `ChunkHeight`.
- **Measured**: focused load 9.2 s, 222 chunks then 214 after teleports, 0 empty meshes; >2 min PIE
  with 0 Error/Chaos/StateTree. Suite 84/84. No collision/async change.
- **Evidence**: `production/evidence/height-bounded-chunks-2026-12-12.md`.
- **Next**: worker generation separately; dedicated voxel collision before any async cook.

### 32. Render presets, upscalers and TSR (`UGameSettingsSubsystem`, `USettingsWidget`)

- **Presets**: Quality (native 100 %, default below 1440p), Performance (67 %, first-run default
  at 1440p and above), Custom (50–100 % slider). Stored as `GraphicsPreset` + `ResolutionScale` in
  `[Lamplighter.GameSettings]`, applied at GameInstance init and on every change.
- **Upscalers**: TSR (built in), DLSS 4.5 (optional NVIDIA plugin), FSR 4.1.2 (optional project
  plugin) and TAA (native, cheaper AA). `Upscaler` is persisted; only available entries are listed;
  applying one disables the others. Defaults stay TSR/Quality below 1440p, TSR/Performance at 1440p.
- **Frame Generation (experimental)**: DLSS-G 2X via Streamline, off by default. The plugin is
  disabled in the uproject because it adds ~2.8 ms when loaded; the 143 Hz display caps presented
  FPS at ~140–148 and the base frame is paced to half the refresh. Enable `StreamlineDLSSG` in the
  editor for a 240 Hz+ display. See ADR-0036.
- **Renderer mapping**: `r.AntiAliasingMethod=4` + `r.TemporalAA.Upsampling=1`; TSR uses
  `r.ScreenPercentage`, DLSS `r.NGX.DLSS.Enable` + screen percentage, FSR
  `r.FidelityFX.FSR.Enabled` + `QualityMode` (100/67/59/50 → Native/Quality/Balanced/Performance),
  TAA `r.AntiAliasingMethod=2` + screen percentage.
- **UI**: "Upscaler" dropdown, "Profil graphique" dropdown, "Résolution interne (%)" slider and
  a note that changes with the selected technique.
- **Measured** (RTX 4070 Ti, clean pass, no background game): 1600×900 67 % — TSR 6.27 ms / GPU
  5.58, DLSS 6.22 / 5.48, FSR 6.09 / 5.26; 2560×1440 67 % — TSR 7.98 / 7.26, DLSS 7.64 / 6.78,
  FSR 7.42 / 6.61; 1440p native Quality 11.33 / 10.62 (~88 FPS); 1440p 50 % 7.05 / 6.21. Peak
  VRAM 6.3 GB. TSR remains the default; all three are competitive.
- **Native 1440p budget**: Lumen GI+reflections 1.09 ms, shadows 0.67 ms, volumetrics 0.71 ms,
  TSR→TAA 1.48 ms; the remaining ~8 ms is base pass + post + submission. Resolution preset is the
  main lever; TAA is the optional native AA economy.
- **Install**: DLSS in `Engine/Plugins/Marketplace/DLSS` (v8.9.0); FSR in `Plugins/FSR`
  (v4.1.2, git-ignored) with `Docs/patches/fsr-4.1.2-ue5.8.2-adapter-guard.patch`; plugins are
  optional in the uproject. See `Docs/architecture/adr-0035-dlss-fsr-upscalers.md`.
- **Evidence**: `production/evidence/render-presets-2026-12-12.md`.

### 33. Worker terrain generation (VOX-04a)

- **Worker pass**: `LaunchAsyncTerrainGeneration` copies `FVoxelTerrainSettings` and runs
  `LamplighterTerrain::GenerateChunk` on `EAsyncExecution::ThreadPool`; the worker writes only
  `FVoxelTerrainResult` (no UObject, no chunk actor).
- **Publication**: `PublishGeneratedChunk` stays on the Game Thread and applies trees, village,
  POI, saved deltas, `ApplyPendingData` and the mesh launch. Results publish nearest-first;
  stale chunks are dropped and an invalid result forces a synchronous rebuild.
- **Bounds**: at most 128 worker passes are in flight (`MaxPendingTerrainGens`); the nearest-first
  `GenerationQueue` keeps the rest for the next tick.
- **Mesh coalescing**: one snapshot mesh job per chunk. Repeated neighbour requests set a dirty
  flag and rebuild once when the job lands; neighbours without data are skipped.
- **CVar**: `mdw.Voxel.AsyncGeneration` defaults to **1**; `0` is a tested fallback.
- **Load safety**: persistent mobs activate only after `IsPlayerReleased()`, restored records are
  snapped onto the floor, and the player ignores damage while the loading gate is closed.
- **Measured** (standalone, focused): load 15.2 → **8.4–8.6 s** after coalescing; flying route
  600 frames: sync 7.26/18.85/22.35 ms (p50/p95/p99) vs worker **7.56/16.59/19.92**;
  over-16.7 ms 9.3 % → 5.0 %. Fixed pose unchanged (7.68 vs 7.66 ms). Mesh throughput
  (~30/s) is now the load bottleneck.
- **Tests**: `Lamplighter.Voxel.TerrainParallelDeterministic` plus the existing determinism and
  invariant tests; suite **86/86**.
- **Evidence**: `production/evidence/vox-04a-worker-generation-2026-12-12.md`; ADR-0037.
- **Next**: VOX-04b dedicated voxel collision representation (collision-only greedy mesh); no
  async cook on `UProceduralMeshComponent`.

### 34. Dedicated greedy collision mesh (VOX-04b)

- **Mesher**: `FVoxelCollisionMesher` reads a snapshot and emits solid faces exposed to a
  non-solid neighbour, merged into maximal coplanar rectangles. Positions/indices/axis normals
  only; no UV, tangent or vertex colour.
- **Components**: `AChunkActor::CollisionMesh` is an invisible `UProceduralMeshComponent`
  (`QueryAndPhysics`, `ECC_WorldStatic`, complex-as-simple). The render `ProceduralMesh` has
  collision disabled; `NonSolidMesh` keeps its QueryOnly torch collision.
- **Publication**: the snapshot worker fills `FVoxelMeshResult::Collision`; `ApplyMeshData`
  applies render sections without collision and the collision section with collision.
  Synchronous cook, one-step `CreateMeshSection` on topology change.
- **Safety**: entity records activate only when `IsChunkCollisionReady`; `GuardPlayerCollision`
  freezes the pawn while its chunk has no collision and clamps a sinking pawn to the last safe
  location. `-VoxelBenchNoMobs` also stops record activation.
- **Bench**: `VoxelBenchPose` now parses commas (`bShouldStopOnSeparator=false`), applies before
  the warmup and waits for the ring around the pose; `-VoxelBenchWalk` / `-VoxelBenchJump`
  exercise real character physics and the fly pass keeps the authored Z.
- **Measured**: load **8.5 → 2.6 s**; fixed pose p50 7.94 ms / GT 3.50 / GPU 7.13; fly 600 frames
  p95 12.41 / p99 15.69 with 0.3 % >16.7 ms; walk 1800 frames p95 11.44 / p99 12.03 with 0 %
  >16.7 ms; 0 missing chunks, 0 falls, 0 stuck mobs.
- **Tests**: `Lamplighter.Voxel.CollisionMesherFlatSlab`, `.CollisionMesherCoversExposedFaces`,
  `.CollisionMeshTrace`; suite **89/89**.
- **Evidence**: `production/evidence/vox-04b-collision-mesh-2026-12-12.md`; ADR-0038.
- **Next**: VOX-04c (worker light) and a real async collision path only if a new representation
  replaces the PMC trimesh.

### 35. Worker-extracted light sources (VOX-04c)

- **Extraction**: `LamplighterLight::ExtractSources` reads a snapshot and returns torch/electric
  lamp positions in world voxel coordinates. It runs on the snapshot mesh worker; the list travels
  in `FVoxelMeshResult::LightSources` and is published by `ApplyMeshResult` on a matching revision.
- **Cache**: `AChunkActor::LightSources` feeds `UpdateTorchLights`, `HasLightSourceNear` and the
  powered-lamp lookup. Queries iterate the sparse list in the chunks covering the radius instead
  of probing a 17³ cube with `GetVoxelAt`.
- **Sky**: `AChunkActor::IsSkyExposedAbove` scans the block column directly (byte reads); exact
  shafts/overhangs, no chunk-map lookup per block.
- **Power**: `GetPowerLightAt` iterates cached lamps and checks `IsLampPoweredAt` only for those;
  `RefreshLightSources` still re-evaluates the pool when power changes.
- **Measured**: fixed pose with mobs, 86 initialized, GT p50 **4.47 ms** / p95 5.43; frame p50
  7.74 / p95 8.61; 0 stuck, 0 falls, 0 missing chunks, 0 errors.
- **Tests**: `Lamplighter.Light.SourceExtraction`, `.SkyExposure`, `.CachedSourceQuery`; suite
  **92/92**.
- **Evidence**: `production/evidence/vox-04c-worker-light-2026-12-12.md`; ADR-0039.
- **Remaining**: full baked light propagation (torch flood fill/skylight into caves) for VOX-06;
  the renderer keeps pooled point lights and vertex AO.

### 36. Item registry and item-id quick slots (ITEM-01a)

- **Ids**: 1..255 mirror block ids; non-block items start at 1000 and are never renumbered.
- **Registry**: `FItemRegistry` loads `Config/Items.json` once. Block rows are synthesized from
  `EBlockType`; JSON adds non-block items (`iron_ingot` 1001, `gold_ingot` 1002, `diamond` 1003,
  `emerald` 1004, `coal` 1005, `charcoal` 1006, `stick` 1007, nuggets 1008/1009) with max stack,
  provisional `icon_block_id` and a future icon path. Duplicate ids/keys are rejected.
- **Quick slots**: `FQuickSlotData.ItemID` is authoritative; `BlockID` is a normalized legacy
  mirror for the Blueprint HUD/placement. `TryAddItemToPlayerInventoryById` is the item path;
  the block-id function forwards to it. `mdw.Items.Give <id> [count]` grants items.
- **Save v3**: per-slot `int32 ItemID`; v1/v2 saves still read (`ItemID = BlockID`). New saves are
  version 3.
- **UI**: the native inventory resolves icon/name from the registry (provisional block icon
  fallback); screenshot `production/evidence/item-01-inventory.png` shows Iron Ingot ×5 selected.
- **Smelting (ITEM-01b)**: `GetSmeltResultItem` maps 7→1001, 9→1002, 5→1006, 27→1005, 18→21,
  3→4; coal/charcoal 80 s, log 15 s, planks 10 s. `SmeltItemById` + `mdw.Smelt` use the same burn
  timer. The legacy block-id furnace path is unchanged; the BP furnace UI wiring remains.
- **Pickups (ITEM-02a)**: `ABlockItemPickup.ItemID` is authoritative; `BlockID` is the
  display/icon proxy (block id or provisional icon block). `InitializePickupById` uses the
  registry for identity/max stack and the proxy texture for the mini-cube; world merge and the
  inventory grant use ItemID. `DropItemFromInventory` now drops non-block items.
- **Native furnace (ITEM-02b/c, CRAFT-02b)**: a separate item-mode furnace state in
  `UCraftingSmeltingSystem` (`FItemFurnaceState`: input/fuel/output, burn/cook timers), keyed by
  the placed Furnace voxel. `TickItemFurnaceState` cooks each block independently; the legacy
  fields remain the default for one-shot calls and tests. `ServiceFurnaceFromInventoryAtVoxel`
  runs on Furnace interaction: collect output into quick slots, then load up to 8 ore and 8 fuel
  for that voxel. `UFurnaceWidget` is the native **FOURNAGE** panel (ore/fuel/output, progress,
  flame countdown, RÉCUPÉRER/FERMER) opened with the voxel; screenshot
  `production/evidence/furnace-panel.png`. Breaking a furnace drops its contents and removes the
  state. The per-voxel records are saved in `World.dat` v7 (v6 global record remains readable and
  migrates to the first furnace opened); a restored run shows the same ore/fuel/output and flame
  countdown (`production/evidence/furnace-per-voxel-restored.png`). The legacy `OnFurnaceOpened`
  broadcast is kept for Blueprint compatibility.
- **Containers (ITEM-02d/e)**: barrel interaction opens `UContainerWidget` (RELIQUAIRE etc.) with
  one row per stack and PRENDRE/TOUT PRENDRE; remaining stacks persist in save v5
  (`FPOIContainerState`).
- **HUD (ITEM-02f)**: `RefreshQuickSlotVisual` treats a slot as filled from `ItemID` even when
  `BlockID` is 0, resolves the registry icon first and the block texture as fallback; the selected
  slot uses the registry name. `WB_QuickSlots` still has no count text widget (UI-01 restyle).
- **Not yet**: item view model/drag-drop, split stacks, per-furnace persistence (CRAFT-02), authored
  item meshes/icons, container families beyond the chapel.
- **Tests**: `Lamplighter.Items.Registry`, `.QuickSlotItemID`, `.QuickSlotRemoval`,
  `.PickupInitialization`, `Lamplighter.Save.QuickSlotItemID`,
  `Lamplighter.Crafting.ItemIdRecipes`, `.ItemFurnace`,
  `Lamplighter.Crafting.RegistryMatch/RegistryValidation`; suite **101/101**. ADR-0040; evidence
  `item-01a-registry-2026-12-12.md`, `item-01b-recipes-2026-12-12.md`,
  `item-02a-pickups-2026-12-12.md`, `item-02b-native-furnace-2026-12-12.md`,
  `item-02d-container-panel-2026-12-12.md`, `item-02e-container-stacks-2026-12-12.md`,
  `item-02f-hud-items-2026-12-12.md`.

---

### 37. Crafting recipe registry (CRAFT-01)

- **Data**: `Config/Recipes.json` lists 18 validated recipes: shaped (sticks, crafting table,
  coal/charcoal torch, iron/gold/diamond/emerald blocks, furnace, generator, lamp, battery) and
  shapeless (log→planks, block→9 ingots/gems, 1 iron→6 cables) plus the furnace/power acquisition
  recipes. Stations are `hand` and `table`; hand recipes also work at the table.
- **Model**: `FCraftingRecipe` (id, station, pattern+key or shapeless multiset, optional mirror,
  output item/count) and `FCraftingMatch` (recipe id, output, consumed cell indices).
- **Matching**: patterned recipes are trimmed to their used bounding box and matched at any 3×3
  offset; mirrors are rejected unless `mirror` is true. Shapeless recipes require the exact item
  multiset. Shaped recipes win over shapeless (ingredient count descending, id ascending); a grid
  with extra items never matches.
- **Validation**: unique ids, known item ids (through `FItemRegistry`), output 1..64, pattern
  1..3 rows/columns with every used char keyed and every key used, neither/both of
  pattern/shapeless rejected.
- **API**: `FCraftingRecipeRegistry::Get()`, `FindById`, `Num`, `GetRecipeIds`, `TryMatch`;
  `ValidateRecipe` and `MatchRecipe` are exposed as pure helpers. `mdw.Craft.List` logs the loaded
  catalog in any build.
- **Panel (CRAFT-01b/c)**: `UCraftingWidget` (**ÉTABLI**) shows the 3×3 grid, live SORTIE preview,
  FABRIQUER/VIDER/FERMER and the nine quick slots. Clicking a quick slot moves one unit into the
  first empty cell; clicking a cell returns it; FABRIQUER consumes one unit per matched cell and
  grants the output; closing returns every grid stack (overflow becomes a pickup). Crafting Table
  interaction opens it and still broadcasts `OnCraftingTableOpened`.
- **Drag/drop (CRAFT-01c/d)**: `UCraftSlotWidget` captures the mouse; a 6 px move starts a manual
  drag with a floating icon/count ghost, a release without movement is a click. Quick slot → grid
  moves the whole stack (merge up to 64), grid → quick slot moves it into the target/any slot
  (remainder stays in the grid), grid → grid moves/merges, quick slot → quick slot moves/merges or
  swaps. Targets are resolved from cached slot geometry; the 0.5 s refresh is skipped while
  dragging. Right-click moves half the stack (rounded up) through the same transfers
  (`GetStackSplitCount`); the status reports `MOITIÉ PLACÉE/RENDUE : ×N`.
- **Recipe book (CRAFT-01f/g)**: the shared `URecipeBookWidget` lists recipes for a station (hand
  recipes included) with output icon/name, ingredient counts and a craftable-first order. A
  TOUT/FABRICABLES toggle filters to recipes the quick slots can supply. Clicking a row broadcasts
  `OnRecipeChosen`; the ÉTABLI host fills the 3×3 (trimmed shape at the top-left, shapeless in
  sequence) and the portable 2×2 host fills its hand grid. FABRIQUER then crafts normally. Missing
  materials leave the grid untouched and report `INGRÉDIENTS MANQUANTS` in the table panel.
- **Tests/evidence**: `Lamplighter.Crafting.RegistryMatch` (shapeless, shaped, offsets, station
  eligibility, exact multiset, torch variants, station lists/ingredient counts) and
  `.RegistryValidation` (mirror opt-in, malformed recipes), plus
  `Lamplighter.Items.QuickSlotRemoval` (exact and slot-specific removal). Standalone
  `mdw.Craft.List` loads 13 recipes; a real Win32 mouse run validates inventory → grid, grid →
  inventory and inventory ↔ inventory transfers (`craft-drag-before/mid/after.png`) and the
  recipe book auto-fill/craft (`recipe-book-before/filled/crafted.png`) and the portable 2×2 book
  (`inventory-book-before/grid/after.png`); suite **102/102**. Evidence
  `production/evidence/craft-01-recipes-2026-12-12.md`,
  `production/evidence/craft-01b-crafting-panel-2026-12-12.md`,
  `production/evidence/craft-01c-drag-drop-2026-12-12.md`,
  `production/evidence/craft-01f-recipe-book-2026-12-13.md`,
  `production/evidence/craft-01g-hand-recipe-book-2026-12-13.md`; ADR-0042.
- **Not yet**: split/half stacks in the crafting table panel itself.

### 38. Authored UI icons (UI-01f)

- **Art**: 15 Gemini-generated icons — iron/gold ingot, iron/gold nugget, diamond, emerald,
  coal, charcoal, stick, crafting table, furnace, generator, electric lamp, battery, cable.
  Style: 3/4 view, sodium rim light, dark outline, flat magenta key background.
- **Files**: `Content/UI/Icons/<key>.png` (256×256, transparent). Raw magenta JPEGs stay in
  `Content/UI/Icons/Raw`. `Tools/process_ui_icons.py` chroma-keys magenta, despills the edge,
  crops to content, fits every icon into the same canvas with a premultiplied resize, applies a
  small exposure lift to very dark materials and writes the contact sheet
  (`Saved/Screenshots/UI/icons-contact-sheet.png`).
- **Runtime**: `UI/IconLibrary.h` imports `<key>.png` on first use with
  `FImageUtils::ImportFileAsTexture2D`, sets sRGB / bilinear / clamped / no-mip / `TEXTUREGROUP_UI`,
  roots the texture and caches it. Game Thread only; `FlushCache` supports tests and live tuning.
- **Resolution order**: `FItemRegistry::GetIcon` → `IconPath` UTexture2D asset → key PNG → block
  texture. `AChunkActor::GetBlockIconTexture` uses the authored icon for blocks 15, 16 and 28–31;
  natural blocks keep the Patrix texture and the `/Game/Textures/Blocks` fallback.
- **Packaging**: `+DirectoriesToAlwaysStageAsNonUFS=(Path="UI/Icons")` in
  `Config/DefaultGame.ini` so the PNGs ship in cooked builds.
- **Bench**: `-VoxelBenchIconGallery` fills the nine slots with item icons;
  `-VoxelBenchIconGalleryBlocks` uses the crafted/power blocks, then opens the inventory and
  captures `icon-gallery` / `icon-gallery-blocks`. The run must pass the gameplay map
  (`/Game/FirstPerson/Lvl_FirstPersonTest`); launching the default map leaves the bench on
  `Lvl_MainMenu`, where no generator exists and the warmup gate never opens.
- **Tests/evidence**: `Lamplighter.UI.IconFiles` (all 15 files, PNG signature, 256×256) and
  `.IconTextures` (import, size, sRGB, UI group, cache, unknown key). Suite **105/105**.
  Evidence `production/evidence/ui-01f-authored-icons-2026-12-13.md`; ADR-0045.
- **Not yet**: migrate the PNGs to imported UTexture2D assets (`IconPath`) for shipping
  compression; tool/status/HUD-chrome art and container/furnace header art remain default.

### 39. Native quick-slot HUD (UI-01g)

- **Widget**: `UQuickSlotsWidget` builds the hotbar natively: nine 48 px slots, 2 px gaps, a 1 px
  framed dark plaque, 34 px icons, mono counts, a 2 px sodium selection ring (no glow), the
  selected item name and the 4 s 1.000 → 1.008 breathing scale. It is hit-test invisible and
  reads `UQuickSlotsInventorySystem` every 0.15 s; it owns no gameplay state.
- **Reflection bridge**: the widget exposes `SelectedID` (`int32`), a `SelectedSlotID` UFUNCTION,
  an `ItemImages` array and widgets named `ImageItem1..9`, `Count1..9`, `ItemName`, so the existing
  `RefreshQuickSlotVisual` / `SetSelectedQuickSlotIndex` / `GetSelectedQuickSlotIndex` code works
  unchanged. `ResolveQuickSlotsWidget` prefers the controller's native HUD.
- **Legacy Blueprint retired (UI-01i)**: `WB_HUD`/`WB_QuickSlots` and every HUD variable/node in
  `AC_Inventory`, `AC_DestroySystem`, `AC_BlockPlacement`, `BP_HorrorCharacter` and `BPI_Inventory`
  were removed and both assets deleted (ADR-0048). The mouse wheel now uses native `IA_SwitchItem`
  selection; number keys 1–9 stay native.
- **D10 bar removal**: `UI_Horror` (a single legacy health/stamina bar) is collapsed by the native
  scan; damage feedback remains the `UCombatFeedbackWidget` vignette. `UQuickSlotCountOverlay` is
  no longer created; the native HUD draws counts.
- **Debug**: `-VoxelBenchDumpHud` logs every viewport widget class and the remaining `UI_Horror`
  tree; `mdw.Debug.DumpBlueprintGraphs` / `mdw.Debug.PortLegacyHud` are the editor HUD-port tools.
- **Tests/evidence**: `Lamplighter.UI.QuickSlotHudContract` (reflection names, nine slots,
  hit-test-invisible default); suite **106/106**. Evidence
  `production/evidence/ui-01g-native-hud-2026-12-13.md`; ADR-0046.
- **Not yet**: native reticle and block tooltip (still `WB_HUD`), subtitles, light/fuel arc.

### 40. Native reticle and block tooltip (UI-01h)

- **Widget**: `UReticleWidget` draws a 6 px `Void` box with a 4 px `Bone` child (4 px dot + 1 px
  outline) and a compact block tooltip: 1 px `Raised` edge, 88 % `Void` scrim, 24 px block icon,
  name in mono 12 `Bone`, durability in mono 10 `Bone * 0.62`, max 260 px, 14 px above the dot.
- **Data**: a 10 Hz `AWorldGenerator::TraceForBlock` with the player camera (500 cm) gives the
  block; `FBlockHelpers::GetBlockDisplayName` the name; the new public
  `AWorldGenerator::GetBlockDurability` wraps the private table lookup; the icon resolves through
  `AChunkActor::GetBlockIconTexture` (authored icons for crafted/power blocks).
- **Behaviour**: 120 ms dwell on a stable target, 150 ms fade (`FInterpConstantTo`), immediate hide
  while `AGameplayPlayerController::IsAnyPanelOpen()`; the reticle stays at the screen centre.
- **Legacy HUD retired**: `WB_HUD`/`WB_QuickSlots` were deleted by the UI-01i surgery; the reticle
  and block tooltip are entirely native. `UI_Horror`'s bar remains collapsed per D10.
- **Tests/evidence**: `Lamplighter.UI.ReticleHudContract`; suite **109/109**; standalone galleries
  `ui-01h-hud-items.png`, `ui-01h-hud-blocks.png`, `ui-01h-hud-inventory.png`; ADR-0047.
- **Not yet**: crosshair fade after 3 s without an interactable, light/fuel arc, subtitles.

### 41. Legacy HUD retirement and native placement (UI-01i)

- **Deletion**: `WB_HUD` and `WB_QuickSlots` are deleted. The editor command
  `mdw.Debug.PortLegacyHud dry|apply|delete` removed the HUD nodes/variables from `AC_Inventory`,
  `AC_DestroySystem`, `AC_BlockPlacement`, `BP_HorrorCharacter` and `BPI_Inventory` in two passes,
  recompiled/saved, checked the asset-registry referencers and deleted both assets
  (`delete result: 2`). ADR-0048.
- **Input**: mouse wheel `IA_SwitchItem` (Axis1D) is bound natively with an 80 ms cooldown and a
  clamped selected index. Right mouse button is bound to the C++ placement pipeline;
  `bCppOwnsPlacement` defaults to true. `TryPlaceBlock` consumes the item.
- **Residual**: the `AC_BlockPlacement` component still exists on the character (HUD-free,
  `PlaceBlock` event dormant); `BPI_Inventory` is an empty interface asset after `GetHUDRef` was
  removed. Both are cleanup candidates.
- **Validation**: `ui-01i-hud-native.png`, `ui-01i-hud-inventory.png`,
  `ui-01i-place-table-panel.png`; place-table at (3,2,78) and interaction return 1; purge removed
  the two test tables; suite **109/109**; evidence
  `production/evidence/ui-01i-legacy-hud-retired-2026-12-13.md`.

## Sky and Time-of-Day (Celestial Vault)

- **Owner**: `ACelestialVaultDaySequenceActor` (engine plugin `CelestialVault`, depends on
  `DaySequence`). Enabled in `Lamplighter.uproject` since 2026-12-07. See
  `Docs/architecture/adr-0024-celestial-vault-sky.md`.
- **Placement**: one instance in `/Game/FirstPerson/Lvl_FirstPersonTest` at the origin, configured
  with `DSCA_CelestialVault`, `DT_HYGCatalog_10K`, `DT_SolarSystemPlanets`, latitude 48.85 /
  longitude 2.35, `RunDayCycle = false`.
- **What the vault owns**: sun and moon directional lights, `SkyAtmosphere`, `SkyLight`
  (real-time capture), `ExponentialHeightFog`, `VolumetricCloud`, the deep-sky dome (`Is Sky`
  material), the star instanced meshes and the moon disc.
- **What `UDayNightCycleSystem` keeps**: the simulation clock, the weather state machine, fog
  density, rain/ash fields, mob modifiers, and exposure.
- **Clock bridge**: `Hours24 = fmod(TimeOfDay * 24 + 6, 24)` pushed through `SetTimeOfDay` when it
  changes by more than one in-game minute (TimeOfDay 0.0 = 06:00).
- **Legacy actors**: the level still contains a standalone `DirectionalLight`, `SkyLight`,
  `SkyAtmosphere`, `ExponentialHeightFog`, `VolumetricCloud` and `SM_SkySphere`. They are disabled
  at runtime when a vault is found (light intensity zeroed, light/fog/atmosphere/cloud components
  hidden, sky sphere hidden). `SetActorHiddenInGame` alone does not switch a light off.
- **Exposure**: both post-process volumes (level and the vault's own) are pinned to
  `Min = Max = EV100`, lerped from `NightExposureEV100` (7.0) to `DayExposureEV100` (13.5) with the
  sun elevation. Without this the vault's `-2..20 EV` auto range exposed night scenes like daylight.
- **Sun / moon**: `SunIntensity = 120000 * clamp(Elevation / 8, 0, 1)`;
  `MoonIntensity = lerp(NightMoonLightIntensity = 40, 0, DayFactor)`. Volumetric clouds are hidden
  while `DayFactor <= 0.05` so stars stay visible.
- **Look overrides** in `/Game/Weather`: `MI_MdwStars` (parent `MI_Stars`, MagnitudeOffset -6,
  Global Size Factor 2.4), `MI_MdwDeepSky` (parent `MI_CelestialVault`, Background Intensity 1.6),
  applied by `UDayNightCycleSystem::ResolveEnvironmentActors`.
- **Diagnostics**: `-VisualAudit` captures `01-noon-clear`, `02-night-clear`, `03-noon-rain`,
  `04-noon-fog`, `05-dusk-ash`, `06-mobs` into `Saved/Screenshots/VisualAudit` with a 5 s settle per
  preset.

### Mise a jour 2026-12-07 (ciel profond + meteo)
- Fond de ciel : `MI_MdwDeepSky` utilise `T_MdwMilkyWay` (panorama ESO CC BY 4.0) comme
  `Background Texture` ; `MI_MdwStars` (MI_Stars) rend les etoiles plus brillantes et plus grosses.
- La meteo ne depend plus des transitions jour/nuit : elle tourne sur son propre minuteur, avec
  pluie/fog/ash possibles a toute heure. Le soleil est attenue par `CurrentAmbientLightFactor`.
- La densite de brouillard derive en continu (`FogVariation`) en plus de l'etat meteo.
- `-NightRotate` verrouille la camera et capture 22:00/23:00/00:00/01:00 pour prouver la rotation du ciel.

---

## Audio, subtitles and accessibility (v0.5)

### `UGameplayAudioSubsystem`
Ticking world subsystem (`Audio/GameplayAudioSubsystem.h`) that synthesises every gameplay sound
as a `USoundWaveProcedural`; the build ships no WAV assets.

- **Cue table**: `LamplighterAudio::GetSfxSpec` in `Audio/ProceduralSfx.h` is value-only
  (duration, start/end frequency, noise, volume, pitch variation, second tone, tremolo). Tests
  cover duration/frequency/volume, material mapping, footstep cadence, ambience selection and
  variant pitch.
- **Material mapping**: `BreakCueForBlock`, `PlaceCueForBlock`, `FootstepCueForBlock` split blocks
  into stone, wood, soft and glass families.
- **World hooks**: binds `AWorldGenerator::OnBlockMiningCompleted` and `OnBlockPlaced`;
  `PlayPlacementFeedback` broadcasts `OnBlockPlaced`. Pickup calls from
  `ABlockItemPickup::TryAddToPlayerInventory`, mobs from `AMobCharacter::ProcessAttack` and
  `HandleDeath`, the Angel from `UWeepingAngelComponent::TryBreach`.
- **Footsteps**: local player only, while walking on the ground at >5 cm/s; interval from
  `GetFootstepInterval(Speed)`; material from the voxel below; alternating foot variants.
- **Ambience**: timer every 14–26 s; `AmbienceFor(TimeOfDay, bUnderground, Variant)` picks day,
  night or underground. `PlayAmbientBed` is staggered 9 s after world begin play.
- **Diagnostics**: `GetSfxCount`, `GetFootstepCount`, `GetAmbientCount`, `GetTickCount`.
- No-ops on dedicated servers, headless runs and worlds without an audio device.

### `USubtitleSubsystem` / `USubtitleWidget`
- `USubtitleSubsystem::ShowSubtitle(Speaker, Line, Duration, SpeakerColor)` publishes
  `FLamplighterSubtitleCue` through `OnSubtitleShown`; identical lines within 0.5 s are ignored.
- `USubtitleWidget` is created by `AGameplayPlayerController` at Z-order 35. It renders one cue at
  the bottom centre, 168 px above the bottom, with a sodium speaker label and a wrapped bone line
  on a dark scrim. It reads `bSubtitles` and `SubtitleSize` from `UGameSettingsSubsystem` and
  fades in/out over 0.12/0.25 s.
- Published cues: mob presence/death, Angel breach and pickups. Attack grunts are deliberately
  not subtitled to avoid spam.

### Accessibility
- `UGameSettingsSubsystem::ApplyAccessibilitySettings` calls
  `FSlateApplication::SetApplicationScale(Settings.UITextScale)` on load and whenever the
  `UITextScale` setter runs. The range is 0.85–1.30.
- `LamplighterUI::CriticalIndicatorColor(In, Mode)` remaps critical indicator colours for
  deuteranopia (1), protanopia (2) and tritanopia (3), preserving alpha and luminance scaling.
  `UCombatFeedbackWidget` applies it to the damage vignette; `UCombatCueSubsystem` applies it to
  the world impact flash and hit cue.
- `USubtitleWidget` applies the subtitle toggle and size live; camera shake is already scaled by
  `GetCameraShake()` in `AGameplayPlayerController::HandlePlayerDamaged`.

### Reticle crosshair fade
`UReticleWidget` fades the 4 px dot over 120 ms after 3 s without a stable interactable, and
forces it to 0 while `AGameplayPlayerController::IsAnyPanelOpen()` is true. The target comes from
`AChunkActor::GetGlobalTargetedBlockVoxel` (the same camera ray as the block tooltip), not the
legacy cached block type that flickered when the camera swept the sky.

### Input rebinding
`UInputBindingSubsystem` owns nineteen actions: Move Forward/Back/Left/Right, Jump, Mine, Place,
Quick Slot 1–9, Inventory, Close Panel, Drop Item. Raw hotkeys are read by
`AGameplayPlayerController::InputKey` before `Super`; movement, jump, mine and place rewrite
`IMC_Default` in place and call `RequestRebuildControlMappingsUsingContext`. Every change is
persisted in `[Lamplighter.Input]` (`GameUserSettings.ini`). Settings → CONTRÔLES renders three
columns and handles conflict swap, ÉCHAP cancel, reset and rejected swaps. See ADR-0051.

