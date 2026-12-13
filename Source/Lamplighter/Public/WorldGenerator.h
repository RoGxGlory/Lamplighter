#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VoxelDataTypes.h"
#include "Async/Async.h"
#include "VoxelNoise.h"
#include "VoxelPlacementRules.h"
#include "VoxelCaveRules.h"
#include "MiningQueueSystem.h"
#include "CraftingSmeltingSystem.h"
#include "VoxelStructureGenerator.h"
#include "DayNightCycleSystem.h"
#include "MobSpawnerSystem.h"
#include "World/ChunkSimulationDomains.h"
#include "World/WorldSaveSystem.h"
#include "World/POILayout.h"
#include "World/VoxelChunkSnapshot.h"
#include "World/VoxelTerrainGenerator.h"
#include "WorldGenerator.generated.h"

class AChunkActor;
class ABlockHighlightActor;
class ABlockCrackActor;
class APlayerController;
class UEnhancedInputComponent;
class UInputAction;
class UMaterialParameterCollection;
class UPointLightComponent;
struct FVoxelMeshResult;

/** Fired once per attack on a valid block target. Hook for swing animations and per-hit dig sounds/particles. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnToolStrike, FIntVector, VoxelCoord, uint8, BlockID, FVector, WorldLocation);

/** Fired when a crack overlay advances to a new stage (0..9). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCrackStageChanged, FIntVector, VoxelCoord, int32, Stage);

/**
 * Fired once a block placement has been written and its consequences applied.
 *
 * Only successful commits fire it: a rejected placement is deliberately silent in the world and
 * must not produce a feedback event either (`design/gdd/block-placement.md` §3.11).
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnBlockPlaced, FIntVector, VoxelCoord, uint8, BlockID, uint8, Meta);

/**
 * Fired whenever the player makes a noise the world can hear.
 *
 * Placement is the first producer (`NoiseLoudness`: 2 for a torch, 6 for a block). The Angel AI
 * described in `design/gdd/weeping-angels.md` §3.4 is the intended consumer; it does not exist
 * yet, so this delegate is the interface contract in the meantime.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnNoiseEmitted, FVector, WorldLocation, float, Loudness);

/** Fired after a chapel container's one-time loot has been granted. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnPOIContainerLooted, FName, ContainerId, int32, ItemCount);

/**
 * Streaming work measured during one tick of AWorldGenerator, in milliseconds.
 *
 * Diagnostic only. It exists so the benchmark harness (UVoxelBenchSubsystem) and
 * Unreal Insights can report where voxel frame time goes: generation, meshing,
 * neighbour remeshing, deferred remesh and streaming bookkeeping. Gameplay never
 * reads it, so it can be dropped from a shipping build without changing behaviour.
 */
struct FVoxelFrameStats
{
	/** Time spent in UpdateChunkStreaming (queueing, sorting, unloading). */
	double StreamingMs = 0.0;

	/** Time spent in GenerateChunkData (terrain, caves, ores, structures). */
	double GenerationMs = 0.0;

	/** Time spent building procedural mesh sections, including neighbour remeshes. */
	double MeshMs = 0.0;

	/** Time spent draining the deferred remesh queue after a rendering setting change. */
	double RemeshMs = 0.0;

	/** Chunks spawned and generated during this tick. */
	int32 ChunksGenerated = 0;

	/** Chunks remeshed from the deferred queue during this tick. */
	int32 ChunksRemeshed = 0;
};

/** Delegate fired when the crafting table UI should open */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCraftingTableOpened);

/** Delegate fired when the furnace UI should open */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFurnaceOpened);

/**
 * AWorldGenerator
 * 
 * Core coordinator actor responsible for:
 * 1. Procedural 3D voxel terrain generation (continentalness, mountain peaks, 3D cave carving, ore veins, bedrock).
 * 2. Infinite chunk streaming around the player pawn (dynamic loading, generation queuing, dirty mesh rebuilds).
 * 3. Chunk delta persistence (saving and loading user-modified blocks to disk).
 * 4. Coordinating dedicated modular subsystems:
 *    - MiningQueueSystem: Concurrent mining tasks, tool progression, queue capacity.
 *    - CraftingSmeltingSystem: Tool crafting and furnace smelting recipes & fuel burn efficiencies.
 *    - VoxelStructureGenerator: Complete 3D tree canopies, village structures, and flora.
 * 5. Player block interaction raycasts, targeted voxel highlighting, and item pickup spawning.
 */
UCLASS()
class LAMPLIGHTER_API AWorldGenerator : public AActor
{
	GENERATED_BODY()

public:
	AWorldGenerator();

	// ==================== WORLD GENERATION SETTINGS ====================

	/** Lowest render distance a player may select, in chunks (radius around the player). */
	static constexpr int32 MinRenderDistance = 2;

	/** Highest render distance a player may select, in chunks (radius around the player). */
	static constexpr int32 MaxRenderDistance = 64;

	/** Shipped default render distance, in chunks. */
	static constexpr int32 DefaultRenderDistance = 8;

	/** Procedural generation seed */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Settings")
	int32 WorldSeed = 1337;

	/** Player-facing world name, written to the save and shown by the title screen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "World Generation|Settings")
	FString WorldName = TEXT("Maison de verre");

	/**
	 * Render distance in chunks (radius around the player). Runtime-adjustable through
	 * SetRenderDistance(); the last chosen value is persisted in GameUserSettings.ini.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Settings", meta = (ClampMin = "2", ClampMax = "64"))
	int32 RenderDistance = DefaultRenderDistance;

	/**
	 * Radius in chunks where block and entity simulation runs. Capped by RenderDistance so a
	 * simulated chunk is always streamed in. Minecraft separates this from render distance.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Simulation", meta = (ClampMin = "1", ClampMax = "64"))
	int32 SimulationDistance = 8;

	/** Radius in chunks that keeps collision/physics representation active. Always at least SimulationDistance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Simulation", meta = (ClampMin = "1", ClampMax = "64"))
	int32 CollisionActiveDistance = 8;

	/** Shipped default for the leaf rendering mode. */
	static constexpr bool DefaultFastLeaves = true;

	/**
	 * Leaf rendering mode, exposed to the player settings.
	 *
	 * NEUTRALISED: this flag no longer changes the mesh. Every leaf face is generated
	 * again (fancy leaves), because culling the contact between two leaves while the
	 * leaf texture stays alpha-tested produced a hollow shell: the canopy interior
	 * disappeared and thin sections let the player see straight through the tree.
	 *
	 * The property, the getter/setter and the persistence are kept so the player
	 * setting exists today and so the mode can be revived later. Reviving it requires
	 * genuinely opaque leaves first: use the last free vertex-colour channel (R) to mark
	 * leaf faces, feed `max(existing, R)` into the M_Global Opacity Mask, and only then
	 * cull leaf-to-leaf faces again (see Docs/architecture/voxel-performance-plan.md,
	 * lot 3). G now carries the foliage wind flag, so it is no longer available. Do not
	 * re-enable culling before that work lands.
	 *
	 * Set it with SetFastLeaves() so the value is persisted in GameUserSettings.ini.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Settings")
	bool bFastLeaves = DefaultFastLeaves;

	/** Wind animation is off below this multiplier. */
	static constexpr float MinWindStrength = 0.0f;

	/** Highest wind strength a player may select. */
	static constexpr float MaxWindStrength = 2.0f;

	/** Shipped default wind strength. */
	static constexpr float DefaultWindStrength = 1.0f;

	/**
	 * Multiplier on the foliage wind animation; 0 freezes the leaves.
	 *
	 * The animation itself lives in M_Global's World Position Offset, driven by the leaf
	 * flag in vertex-colour channel G, so nothing is remeshed when this changes: the value
	 * goes to the WindStrength scalar of MPC_World and every material reading it follows.
	 *
	 * Set it with SetWindStrength() so the value is persisted in GameUserSettings.ini.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Settings", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WindStrength = DefaultWindStrength;

	/** Height of each chunk in blocks (default 64) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Settings", meta = (ClampMin = "32", ClampMax = "256"))
	int32 ChunkHeight = DEFAULT_CHUNK_SIZE_Z;

	/** Scale of each voxel block in Unreal units (default 100cm = 1m) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Settings")
	float BlockScale = DEFAULT_BLOCK_SCALE;

	/** Master terrain material using Texture2DArray (M_Global) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Rendering")
	UMaterialInterface* TerrainMaterial = nullptr;

	/**
	 * Material Parameter Collection carrying the runtime world knobs (MPC_World).
	 * Loaded from /Game/Materials/MPC_World when left empty.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Rendering")
	TObjectPtr<UMaterialParameterCollection> WorldParameterCollection = nullptr;

	/** Optional Blueprint subclass of ChunkActor (e.g. BP_ChunkActor) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Rendering")
	TSubclassOf<AChunkActor> ChunkActorClass;

	/** Data table containing block definitions (Block_DataTable) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Data")
	UDataTable* BlockDataTable = nullptr;

	/** Enable 3D cavern generation */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Features")
	bool bEnableCaves = true;

	/**
	 * Enable mineshafts and dungeons. Archetypes still carve when this is off, which is the
	 * authoring mode of `cave-generation.md` §5.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Features")
	bool bEnableCaveStructures = true;

	/** Every carving knob of the cave pass. See VoxelCaveRules.h and `cave-generation.md` §7. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Caves")
	FVoxelCaveParams CaveParams;

	/**
	 * Optional per-biome density table (`DT_CaveProfiles`, one row per `EBiomeType`).
	 * When empty, `FCaveRules::GetDefaultProfile()` reproduces the shipped table.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Data")
	UDataTable* CaveProfileTable = nullptr;

	/**
	 * Record the carving archetype of every cave voxel in `AChunkActor::CaveTag`.
	 * Diagnostic only (spawner weighting, probes). Costs one byte per voxel per chunk.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Caves")
	bool bEnableCaveTagging = false;

	/** Enable ore vein distribution (Coal, Iron, Gold, Diamond, Emerald) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Features")
	bool bEnableOres = true;

	/** Enable biome-specific trees and foliage */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Features")
	bool bEnableTrees = true;

	/** Enable authored POIs (region grid, deterministic chapel). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|POI")
	bool bEnablePOIs = true;

	/** Authoring/debug override: every eligible region becomes a chapel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|POI")
	bool bForceChapelPOI = false;

	/** Frequency for base continental terrain noise */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Noise")
	float TerrainFrequency = 0.0035f;

	/** Maximum chunk meshes to build per frame to avoid framerate hitches (legacy, kept for compat) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Performance")
	int32 MaxChunkGenerationsPerFrame = 2;

	/** Time budget (ms) for chunk generation per frame. Replaces the chunk-count cap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Performance", meta = (ClampMin = "0.5", ClampMax = "16.0"))
	float MaxGenerationTimeMs = 4.0f;

	// ==================== DEDICATED MODULAR SUBSYSTEMS ====================

	/** Dedicated subsystem managing concurrent block mining, tool tiers, and queue limits */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mining")
	UMiningQueueSystem* MiningQueueSystem = nullptr;

	/** Dedicated subsystem managing tool crafting upgrades and furnace smelting recipes */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crafting|Smelting")
	UCraftingSmeltingSystem* CraftingSmeltingSystem = nullptr;

	/** Day/night cycle subsystem (20-minute cycle, sun rotation, light queries for mob spawning) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Generation|DayNight")
	UDayNightCycleSystem* DayNightCycleSystem = nullptr;

	/** Hostile mob spawning and despawning subsystem */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "World Generation|Mobs")
	UMobSpawnerSystem* MobSpawnerSystem = nullptr;

	// ==================== BLOCK & VOXEL QUERIES ====================

	/** Returns the 2D texture array slice index for a specific face of a block */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	int32 GetTextureForBlock(uint8 BlockID, EBlockFace Face) const;

	/**
	 * True if the top/bottom face of this block uses a rotationally symmetric (isotropic) texture,
	 * i.e. it can be rotated and phase-shifted per block without looking wrong.
	 * Deliberately keyed on the block ID rather than a texture slice index, because the slice
	 * indices come from Block_DataTable and are not stable.
	 */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	bool IsTopFaceIsotropic(uint8 BlockID) const;

	/** True for natural terrain blocks that should receive the world-space tiling-breakup mask */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	bool IsNaturalTerrainBlock(uint8 BlockID) const;

	// ==================== TOP TEXTURE BLENDING ====================

	/** Enables smooth cross-fading of top-face textures between neighbouring biomes */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Rendering|Blending")
	bool bEnableTopTextureBlending = true;

	/**
	 * Half-width of the biome texture cross-fade, in BLOCKS. The fade distance is divided
	 * by the local biome-field gradient, so the transition is the same physical width
	 * everywhere instead of stretching to dozens of blocks where the fields are flat.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Rendering|Blending", meta = (ClampMin = "0.0", ClampMax = "32.0"))
	float BiomeBlendWidth = 4.0f;

	/** Half-width of the terrain-height ramp across a desert border, in biome-field units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Rendering|Blending", meta = (ClampMin = "0.0", ClampMax = "0.30"))
	float BiomeHeightRamp = 0.06f;

	/**
	 * Field-space jitter added to the biome fields. Makes the border contour interlock in
	 * lobes instead of reading as a clean line. Applied to the shared field sample, so the
	 * hard block assignment and the smooth cross-fade always agree.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Rendering|Blending", meta = (ClampMin = "0.0", ClampMax = "0.25"))
	float BiomeBlendNoise = 0.010f;

	/**
	 * World-space warp amplitude (in blocks) applied to the biome field coordinates.
	 * Low-frequency, so borders meander instead of following the raw noise contour.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Rendering|Blending", meta = (ClampMin = "0.0", ClampMax = "32.0"))
	float BiomeBlendWarp = 3.0f;

	/** Overall strength of the biome cross-fade (0 = disabled, 1 = full) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Rendering|Blending", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BiomeBlendStrength = 1.0f;

	/**
	 * Evaluates the normalized surface-material weights of a world column
	 * (Grass / Sand / Stone). Used by chunk meshing to splat top textures
	 * smoothly between biomes. The values always sum to 1.
	 */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	void GetSurfaceMaterialWeights(int32 WorldX, int32 WorldY, float& OutGrass, float& OutSand, float& OutStone) const;

	/**
	 * Fills a (SizeX+1) x (SizeY+1) grid of normalized surface-material weights for chunk
	 * meshing. Field samples are shared across the whole grid and a one-cell apron is
	 * included so the local gradient can be taken by central differences.
	 */
	void GetSurfaceMaterialWeightGrid(int32 BaseX, int32 BaseY, int32 SizeX, int32 SizeY,
		TArray<float>& OutGrass, TArray<float>& OutSand, TArray<float>& OutStone) const;

	/**
	 * Smooth 0..1 desert factor for a world column: 0 outside the desert threshold,
	 * 1 well inside it, and exactly 0.5 on the contour. Used to ramp the desert terrain
	 * flattening across the border instead of stepping at it.
	 */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	float GetDesertBlendAt(int32 WorldX, int32 WorldY) const;

	/**
	 * Returns true if the block is visually transparent (e.g. Glass, Leaves, Water).
	 *
	 * This is also the face-culling rule: a face is generated when the block on the
	 * other side is transparent. Do not cull a face that sits behind a leaf: the leaf
	 * texture is alpha-tested, so its holes are see-through and culling the block
	 * behind them would punch a hole straight into the world.
	 */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	bool IsBlockTransparent(uint8 BlockID) const;

	/** Computes estimated surface terrain height at global (WorldX, WorldY) block coordinates */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	int32 GetPredictedTerrainHeight(int32 WorldX, int32 WorldY) const;

	/** Public biome query for POI/UI consumers. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Biome")
	EBiomeType SampleBiomeAt(int32 WorldX, int32 WorldY) const { return GetBiomeAt(WorldX, WorldY); }

	/** Query voxel at global block coordinates */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	bool GetVoxelAt(int32 WorldBlockX, int32 WorldBlockY, int32 WorldBlockZ, uint8& OutBlockID) const;

	/** Query voxel at global block coordinates, returning the ID directly (Air when out of the world). */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	uint8 GetBlockAtVoxel(int32 VoxelX, int32 VoxelY, int32 VoxelZ) const;

	/** Query voxel at Unreal world location */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Interaction")
	bool GetBlockAtWorldLocation(const FVector& WorldLocation, uint8& OutBlockID) const;

	/** Break block at world location, updating meshes and spawning dropped item */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Interaction")
	bool BreakBlock(const FVector& WorldLocation, uint8& OutDroppedBlockID);

	/** Break block directly by global voxel coordinate */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Interaction")
	bool BreakBlockAtVoxel(int32 VoxelX, int32 VoxelY, int32 VoxelZ, uint8& OutDroppedBlockID);

	/** Spawns non-deterministic Chaos destruction fragments for the destroyed block */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Chaos")
	void SpawnChaosBlockDestruction(
		const FVector& VoxelCenter,
		uint8 BlockID,
		const FVector& HitNormal = FVector::UpVector,
		const FVector& HitPoint = FVector::ZeroVector
	);

	// ==================== BLOCK PLACEMENT SETTINGS ====================

	/** Maximum distance from the camera to the targeted voxel, in Unreal units (400 cm = 4 blocks). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement", meta = (ClampMin = "50.0", ClampMax = "2000.0"))
	float PlacementReach = 400.0f;

	/** Extra slack added to `PlacementReach` before G1 rejects, in Unreal units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement", meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float PlacementReachTolerance = 0.0f;

	/** Minimum delay between two successful commits, in seconds. 0.20 = at most 5 placements/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float PlaceCooldown = 0.20f;

	/** Allow holding the input to place continuously at the cooldown rate. Off = one press, one block. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement")
	bool bAllowHoldToPlace = false;

	/**
	 * Enable wall-mounted torches. Must stay false until `AChunkActor::AddTorchMesh` honours
	 * `BlockMetadata`, otherwise a wall torch renders as a floor torch inside the wall.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement")
	bool bAllowWallTorches = false;

	/** Enable ceiling-mounted torches. Same renderer limitation as the wall mounts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement")
	bool bAllowCeilingTorches = false;

	/** Safety margin added to the pawn capsule radius when testing G10, in Unreal units. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement", meta = (ClampMin = "0.0", ClampMax = "20.0"))
	float PlacementSkin = 2.0f;

	/** Noise loudness of a normal block placement (`block-placement.md` §4.8). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement", meta = (ClampMin = "0", ClampMax = "15"))
	int32 PlaceNoiseLoudness = 6;

	/** Noise loudness of a torch placement. A torch is a quiet claim on a space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement", meta = (ClampMin = "0", ClampMax = "15"))
	int32 TorchPlaceNoiseLoudness = 2;

	/** Drop the torch that was replaced by a placement instead of silently deleting it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement")
	bool bDropReplacedTorch = true;

	/** How long a crosshair trace stays usable for `PlaceBlock`, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World Generation|Placement", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float PlacementTraceCacheSeconds = 0.5f;

	/** Place block at world location */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Interaction")
	bool PlaceBlock(const FVector& WorldLocation, uint8 BlockID);

	/**
	 * Programmatic placement at an exact voxel.
	 *
	 * Runs the same world transaction as `PlaceBlock` (G2, G5-G10) but skips the player-only gates
	 * (reach, quick-slot consumption, cooldown), so a tool, a mob or a test can place a block.
	 *
	 * @param VoxelX      Global voxel X.
	 * @param VoxelY      Global voxel Y.
	 * @param VoxelZ      Global voxel Z.
	 * @param BlockID     Block to place. 0 is rejected (`NotPlaceable`).
	 * @param MetaRotation Attachment / rotation metadata. 0 for a floor torch.
	 * @param bConsumeItem Decrement the matching quick slot, if the player has one.
	 * @return True when the voxel was written.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Interaction")
	bool PlaceBlockAtVoxel(int32 VoxelX, int32 VoxelY, int32 VoxelZ, uint8 BlockID, uint8 MetaRotation, bool bConsumeItem);

	/** Outcome of the most recent placement attempt. Silent in the world, precise in the logs. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Interaction")
	EPlaceBlockResult GetLastPlacementResult() const { return LastPlacementResult; }

	/**
	 * Impact normal of the most recent successful `TraceForBlock`.
	 * Feeds `ResolvePlacementVoxel` and `AttachDirectionFromNormal`.
	 */
	UFUNCTION(BlueprintPure, Category = "World Generation|Interaction")
	FVector GetLastTargetedHitNormal() const { return LastTargetedHitNormal; }

	/**
	 * Impact point (world space) of the most recent successful `TraceForBlock`.
	 * Feeds `ResolvePlacementVoxel` and the reach gate.
	 */
	UFUNCTION(BlueprintPure, Category = "World Generation|Interaction")
	FVector GetLastTargetedHitPoint() const { return LastTargetedHitPoint; }

	/** Line trace helper to find block to break and block placement location */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Interaction")
	bool TraceForBlock(
		APlayerCameraManager* Camera,
		float MaxDistance,
		FVector& OutBreakBlockWorldPos,
		FVector& OutPlaceBlockWorldPos,
		uint8& OutHitBlockID
	);

	/** Block hardness from Block_DataTable (1.0 fallback); used by the HUD block tooltip. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Interaction")
	float GetBlockDurability(uint8 BlockID) const;

	/** Save all modified chunks to disk */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Save")
	void SaveWorld();

	/**
	 * Change the render distance at runtime, Minecraft-style.
	 *
	 * The requested value is clamped to [MinRenderDistance, MaxRenderDistance], stored in
	 * GameUserSettings.ini so it survives a restart, and applied immediately: chunks inside
	 * the new radius are queued for generation, chunks outside it are saved and unloaded.
	 *
	 * Writes to disk, so call it when the player commits a setting (slider release / Apply),
	 * not every frame while dragging.
	 *
	 * @param NewRenderDistance Requested radius in chunks.
	 * @return The effective render distance after clamping.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Settings")
	int32 SetRenderDistance(int32 NewRenderDistance);

	/** Render distance in chunks currently in effect (clamped to the supported range). */
	UFUNCTION(BlueprintPure, Category = "World Generation|Settings")
	int32 GetRenderDistance() const { return RenderDistance; }

	/**
	 * Stores the leaf rendering preference.
	 *
	 * The value is persisted in GameUserSettings.ini but currently has no visual effect:
	 * the fast-leaf culling is disabled until leaves can be rendered genuinely opaque
	 * (see bFastLeaves). Calling this does not trigger a remesh.
	 *
	 * @param bNewFastLeaves True for fast leaves, false for fancy leaves.
	 * @return The effective value after the change.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Settings")
	bool SetFastLeaves(bool bNewFastLeaves);

	/** Current leaf rendering mode: true = fast leaves, false = fancy leaves. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Settings")
	bool GetFastLeaves() const { return bFastLeaves; }

	/**
	 * Change the foliage wind strength at runtime.
	 *
	 * The requested value is clamped to [MinWindStrength, MaxWindStrength], stored in
	 * GameUserSettings.ini so it survives a restart, and applied immediately by writing the
	 * WindStrength scalar of MPC_World. No chunk is remeshed, so this is safe to call from a
	 * slider drag.
	 *
	 * @param NewWindStrength Requested multiplier; 0 freezes the leaves.
	 * @return The effective wind strength after clamping.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Settings")
	float SetWindStrength(float NewWindStrength);

	/** Wind strength multiplier currently in effect (clamped to the supported range). */
	UFUNCTION(BlueprintPure, Category = "World Generation|Settings")
	float GetWindStrength() const { return WindStrength; }

	// ==================== DIAGNOSTICS ====================

	/** Streaming work measured during the previous tick. Diagnostic only; see FVoxelFrameStats. */
	const FVoxelFrameStats& GetLastFrameStats() const { return LastFrameStats; }

	/** Number of chunks currently spawned and streamed in. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Diagnostics")
	int32 GetActiveChunkCount() const { return ActiveChunks.Num(); }

	/** True when the chunk may run entity AI, spawning, and entity simulation. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Simulation")
	bool IsChunkEntityTicking(const FChunkCoord& Coord) const;

	/** True when a world location falls in an entity-ticking chunk. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Simulation")
	bool IsWorldLocationEntityTicking(const FVector& WorldLocation) const;

	/** True when a world location falls in a block-ticking chunk. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Simulation")
	bool IsWorldLocationBlockTicking(const FVector& WorldLocation) const;

	/** Derived residency/simulation flags for one chunk. */
	EChunkDomainFlags GetChunkDomains(const FChunkCoord& Coord) const;

	/** Number of chunks currently flagged as entity-ticking. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Diagnostics")
	int32 GetEntityTickingChunkCount() const;

	/** Number of chunks queued for generation that have not been spawned yet. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Diagnostics")
	int32 GetPendingGenerationCount() const { return GenerationQueue.Num(); }

	/** Number of chunks waiting for a full remesh after a rendering setting change. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Diagnostics")
	int32 GetPendingRemeshCount() const { return RemeshQueue.Num(); }

	/** Worker mesh results waiting for Game Thread publication (diagnostics). */
	int32 GetPendingMeshPublicationCount() const { return PendingSnapshotMeshes.Num(); }

	/** Convert world position into 2D chunk coordinate */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	FChunkCoord WorldLocationToChunkCoord(const FVector& WorldLocation) const;

	/** Convert world position into global integer voxel coordinates (X, Y, Z) */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	void WorldLocationToVoxelCoord(const FVector& WorldLocation, int32& OutX, int32& OutY, int32& OutZ) const;

	/** Highest solid block Z in a world column, or -1 when the chunk is not loaded. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Voxel")
	int32 GetHeightAtVoxel(int32 WorldBlockX, int32 WorldBlockY) const;

	/** True when a torch is within RadiusBlocks of the voxel (cached source list). */
	bool HasNearbyTorch(const FIntVector& Voxel, int32 RadiusBlocks) const;

	/** Exact sky check: false when a solid block is above the voxel in its column. */
	bool IsVoxelSkyExposed(const FIntVector& Voxel) const;

	/**
	 * True once the spawn area is generated and meshed and the player has been placed on solid
	 * ground. The loading screen stays visible until this flips true.
	 */
	UFUNCTION(BlueprintPure, Category = "World Generation|Streaming")
	bool IsWorldSpawnReady() const { return bWorldSpawnReady; }

	/** True once the whole render-distance ring is generated, meshed and collision-ready. */
	UFUNCTION(BlueprintPure, Category = "World Generation|Streaming")
	bool IsWorldLoadComplete() const;

	/**
	 * True once the loading gate released the pawn. Gameplay that could harm or move the
	 * player (damage, mob activation) stays paused while this is false.
	 */
	UFUNCTION(BlueprintPure, Category = "World Generation|Streaming")
	bool IsPlayerReleased() const { return bPlayerReleased; }

	/** True when the chunk exists, has generated data and a cooked collision section. */
	bool IsChunkCollisionReady(const FChunkCoord& Coord) const;

	/**
	 * Generate the target column if needed, then place the local player on solid ground.
	 * Used by respawn so a death in an unloaded column cannot drop the pawn through the world.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Streaming")
	bool PlacePlayerAtSafeLocation(const FVector& DesiredLocation);

	/** Cached texture/transparency/isotropy tables used by FVoxelChunkSnapshot meshing. */
	void GetMeshLookupTables(
		TArray<int32>& OutFaceTextures,
		TArray<uint8>& OutTransparent,
		TArray<uint8>& OutIsotropic) const;

	// ==================== MINING QUEUE & TOOLS FACADE ====================

	/** Current tool tier (Hand = 1 slot, Wood = 2, Stone = 3, Iron = 4, Diamond = 5, Obsidian = 6) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mining|Tools")
	EToolTier CurrentToolTier = EToolTier::None;

	/** Returns current queue capacity based on equipped tool tier */
	UFUNCTION(BlueprintPure, Category = "Mining|Queue")
	int32 GetMaxQueueSlots() const;

	/** Returns current base mining force based on equipped tool tier */
	UFUNCTION(BlueprintPure, Category = "Mining|Queue")
	float GetToolMiningForce() const;

	/** Updates tool tier, scaling mining force and queue slots */
	UFUNCTION(BlueprintCallable, Category = "Mining|Queue")
	void SetToolTier(EToolTier NewTier);

	/** Queues a block at exact voxel coordinates for destruction */
	UFUNCTION(BlueprintCallable, Category = "Mining|Queue")
	bool QueueBlockBreakAtVoxel(int32 VoxelX, int32 VoxelY, int32 VoxelZ, float MiningForceOverride = -1.0f);

	/** Queues a block at hit location for destruction */
	UFUNCTION(BlueprintCallable, Category = "Mining|Queue")
	bool QueueBlockBreakAtLocation(const FVector& HitLocation, float MiningForceOverride = -1.0f);

	/** Returns number of blocks actively queued/being mined */
	UFUNCTION(BlueprintPure, Category = "Mining|Queue")
	int32 GetMiningQueueCount() const;

	/** Returns active mining tasks array for UI progress bars */
	UFUNCTION(BlueprintPure, Category = "Mining|Queue")
	TArray<FMiningTask> GetActiveMiningTasks() const;

	/** Calculates the mining break time in seconds at the given voxel (Durability / Force). Falls back to 1.0 s. */
	UFUNCTION(BlueprintPure, Category = "Mining|Crack")
	float GetBlockBreakTimeAtVoxel(const FIntVector& VoxelCoord, float MiningForce = 0.0f) const;

	// ==================== MINING CRACK OVERLAY (Blueprint bridge) ====================

	/**
	 * Bridge called by the mining Blueprint (BP_HorrorCharacter) during block-breaking.
	 * Spawns (or reuses) a vanilla-style crack overlay at the given voxel and advances it
	 * to the stage matching Progress01 (0..1). The Blueprint owns the progress source of truth.
	 *
	 * Only one voxel is mined at a time, so any overlay left on another voxel is destroyed here.
	 * @param VoxelCoord Global voxel position of the targeted block.
	 * @param Progress01 Accumulated break time / total time needed, 0..1.
	 */
	UFUNCTION(BlueprintCallable, Category = "Mining|Crack")
	void UpdateCrackMining(const FIntVector& VoxelCoord, float Progress01);

	/**
	 * Single-active-overlay rule: the overlay of ActiveVoxel survives, every other one is stale
	 * (the player changed target without releasing the input). Pure so it can be unit-tested.
	 */
	static bool ShouldKeepCrackOverlay(const FIntVector& OverlayVoxel, const FIntVector& ActiveVoxel);

	/** Destroys all current crack mining overlays (block broke, mining was cancelled, target lost). */
	UFUNCTION(BlueprintCallable, Category = "Mining|Crack")
	void ClearCrackMining();

	// ==================== MINING ANIMATION HOOKS ====================

	/** Fired once per attack on a valid block target. Hook for swing animations and per-hit dig sounds/particles. */
	UPROPERTY(BlueprintAssignable, Category = "Mining|Events")
	FOnToolStrike OnToolStrike;

	/** Fired when a voxel block finishes breaking. Mirrors UMiningQueueSystem::OnBlockMiningCompleted at world scope. */
	UPROPERTY(BlueprintAssignable, Category = "Mining|Events")
	FOnBlockMiningCompleted OnBlockMiningCompleted;

	/** Fired when a crack overlay advances to a new stage (0..9). */
	UPROPERTY(BlueprintAssignable, Category = "Mining|Events")
	FOnCrackStageChanged OnCrackStageChanged;

	/** Fired after a successful placement commit, once the world has changed. */
	UPROPERTY(BlueprintAssignable, Category = "World Generation|Events")
	FOnBlockPlaced OnBlockPlaced;

	/** Fired when the player makes a noise the world can hear (placement is the first producer). */
	UPROPERTY(BlueprintAssignable, Category = "World Generation|Events")
	FOnNoiseEmitted OnNoiseEmitted;

	/** Fired after a chapel container grants its one-time loot. */
	UPROPERTY(BlueprintAssignable, Category = "World Generation|Events")
	FOnPOIContainerLooted OnPOIContainerLooted;

	// ==================== CRAFTING & SMELTING FACADE ====================

	/** Crafts and equips a new tool tier */
	UFUNCTION(BlueprintCallable, Category = "Crafting")
	bool CraftTool(EToolTier DesiredTier, FString& OutMessage);

	/** Checks if a tool tier can be crafted */
	UFUNCTION(BlueprintPure, Category = "Crafting")
	bool CanCraftTool(EToolTier DesiredTier) const;

	/** Remaining burn duration in seconds of current active furnace fuel */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting")
	float FurnaceBurnTimeRemaining = 0.0f;

	/** Total burn duration in seconds of the current furnace fuel */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting")
	float FurnaceTotalBurnTime = 0.0f;

	/** Smelt cooking progress [0.0 - 1.0] */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Smelting")
	float FurnaceSmeltProgress = 0.0f;

	/** Smelts an input block using fuel */
	UFUNCTION(BlueprintCallable, Category = "Smelting")
	bool SmeltItem(uint8 InputBlockID, uint8 FuelBlockID, uint8& OutResultBlockID, FString& OutMessage);

	/** Item-id smelt (ITEM-01b): ores produce ingots/charcoal through the registry ids. */
	UFUNCTION(BlueprintCallable, Category = "Smelting|Items")
	bool SmeltItemById(int32 InputItemID, int32 FuelItemID, int32& OutItemID, FString& OutMessage);

	/** Returns fuel burn duration in seconds (Coal/Charcoal: 80s, Log: 15s, Planks: 10s) */
	UFUNCTION(BlueprintPure, Category = "Smelting")
	static float GetFuelBurnDuration(uint8 FuelBlockID);

	// ==================== LIGHT & POWER ====================

	/** True while the active generator has burn time and powers its field. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Power")
	bool bGeneratorActive = false;

	/** Voxel of the active generator, or (-1,-1,-1) when none is registered. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Power")
	FIntVector GeneratorVoxel = FIntVector(-1, -1, -1);

	/** Remaining burn seconds on the active generator. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Power")
	float GeneratorBurnRemaining = 0.0f;

	/** Seconds one coal block burns. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power", meta = (ClampMin = "5.0", ClampMax = "600.0"))
	float GeneratorBurnSeconds = 80.0f;

	/** Chebyshev radius in which a lamp is powered by the generator (v1 local field). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power", meta = (ClampMin = "1", ClampMax = "32"))
	int32 PowerFieldRadius = 8;

	UFUNCTION(BlueprintPure, Category = "Power")
	bool IsGeneratorActive() const { return bGeneratorActive; }

	UFUNCTION(BlueprintPure, Category = "Power")
	float GetGeneratorBurnRemaining() const { return GeneratorBurnRemaining; }

	UFUNCTION(BlueprintPure, Category = "Power")
	FIntVector GetGeneratorVoxel() const { return GeneratorVoxel; }

	/** True when the lamp at this voxel is inside an active generator's field. */
	UFUNCTION(BlueprintPure, Category = "Power")
	bool IsLampPoweredAt(const FIntVector& LampVoxel) const;

	/** Best powered-lamp light level at a voxel (0 when outside every lamp). */
	UFUNCTION(BlueprintPure, Category = "Power")
	int32 GetPowerLightAt(const FIntVector& Voxel) const;

	/** Battery charge in seconds at a voxel (0 when no battery is tracked there). */
	UFUNCTION(BlueprintPure, Category = "Power")
	float GetBatteryChargeAt(const FIntVector& BatteryVoxel) const;

	/** True when a charged battery powers the lamp at this voxel. */
	UFUNCTION(BlueprintPure, Category = "Power")
	bool IsBatteryPoweringLamp(const FIntVector& LampVoxel) const;

	/** Loot one authored POI container and broadcast OnPOIContainerLooted. */
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	bool LootPOIContainerAtVoxel(const FIntVector& Voxel, AActor* Player);

	/** Take one remaining stack from a container and broadcast the taken amount. */
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	bool TakePOIContainerStackAtVoxel(
		const FIntVector& Voxel,
		AActor* Player,
		int32 StackIndex,
		FName& OutContainerId,
		FPOIItemStack& OutTaken,
		int32& OutRemainingStacks);

	/**
	 * Debug: build a generator -> cables -> lamp + battery network next to the player.
	 * ExtraLamps adds up to four lamps around the second cable; InitialBatteryChargeEU seeds
	 * the battery so a shedding run can start with backup power.
	 */
	void DebugBuildPowerNetwork(int32 ExtraLamps = 0, float InitialBatteryChargeEU = 0.0f);

	/** Debug: log the current cable/battery/lamp power state. */
	void DebugReportPowerNetwork() const;

	/** Debug: remove the coal around the generator and force it offline (battery test). */
	void DebugStopGenerator();

	/** Debug: restore the blocks captured by DebugBuildPowerNetwork. */
	void DebugRemovePowerNetwork();

	/**
	 * Purge the power-test network left near the saved spawn by earlier benchmark runs.
	 * Only known debug block ids are replaced (solid -> Dirt, coal -> Air); anything else is
	 * left untouched. Chunk deltas are written by SetBlockSilently.
	 */
	int32 PurgePowerTestNetwork();

	/** Debug: remove crafting-table blocks around the local player (placement tests). */
	int32 PurgePlacedTables();

	/** Adds a small generator/lamp/coal/battery/cable kit to the player's quick slots (playtest aid). */
	UFUNCTION(BlueprintCallable, Category = "Power")
	void GivePowerKit(
		int32 Generators = 1,
		int32 Lamps = 2,
		int32 Coal = 4,
		int32 Batteries = 1,
		int32 Cables = 8);

	// ==================== BLOCK INTERACTION ====================

	/** Delegate fired when the crafting table UI should open */
	UPROPERTY(BlueprintAssignable, Category = "World Generation|Interaction")
	FOnCraftingTableOpened OnCraftingTableOpened;

	/** Delegate fired when the furnace UI should open */
	UPROPERTY(BlueprintAssignable, Category = "World Generation|Interaction")
	FOnFurnaceOpened OnFurnaceOpened;

	/**
	 * Interact with the currently targeted block (right-click).
	 * If the block is a Crafting Table, opens crafting UI.
	 * If the block is a Furnace, opens smelting UI.
	 * Player must be within 4 blocks of the target.
	 * @return True if an interaction occurred.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Interaction")
	bool InteractWithTargetBlock();

	/**
	 * Native item furnace: take cooked output into the quick slots, then load smeltable ore and
	 * fuel from them. Returns true when the inventory/furnace state changed.
	 */
	bool ServiceFurnaceFromInventory(AActor* Player, int32 MaxLoad = 8);

	/** Service the per-voxel item furnace at a placed Furnace block (CRAFT-02b). */
	bool ServiceFurnaceFromInventoryAtVoxel(
		AActor* Player,
		const FIntVector& Voxel,
		int32 MaxLoad = 8);

	/** Returns the targeted block type (for UI to decide what to open) */
	UFUNCTION(BlueprintPure, Category = "World Generation|Interaction")
	uint8 GetTargetedBlockType() const;

	/** Acquire a torch light from the global pool (max 16, shadowless). */
	UPointLightComponent* AcquireTorchLight();

	/** Return a torch light to the global pool. */
	void ReleaseTorchLight(UPointLightComponent* Light);

	/**
	 * Runs the full ten-gate placement pipeline and, on success, commits the block.
	 *
	 * This is the authoritative C++ entry point; a Blueprint may call it directly to place
	 * a block at an exact voxel. Use `CanPlaceAtVoxel` first if you need to inspect the
	 * rejection reason without committing.
	 *
	 * @param Voxel            Global voxel to write.
	 * @param BlockID          Block to place (0 and non-placeable IDs are rejected).
	 * @param Meta             Attachment/rotation metadata (torch: 0 floor, 1..4 wall).
	 * @param bPlayerInitiated Enables the reach (G1) and cooldown (G4) gates.
	 * @param bConsumeItem     Decrement the matching quick slot on success (G3).
	 * @param ReachOrigin      Camera location, for G1. Ignored when not player-initiated.
	 * @param ReachTarget      Impact point, for G1. Ignored when not player-initiated.
	 * @return Success, or the first gate that rejected the request.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Placement")
	EPlaceBlockResult TryPlaceBlock(
		const FIntVector& Voxel,
		uint8 BlockID,
		uint8 Meta,
		bool bPlayerInitiated,
		bool bConsumeItem,
		const FVector& ReachOrigin,
		const FVector& ReachTarget);

	/**
	 * Dry run of the placement pipeline: evaluates G1, G2 and G4-G10 but writes nothing,
	 * consumes nothing and does not start the cooldown. Safe to call every frame for a
	 * placement ghost.
	 *
	 * G3 (quick-slot ownership) is intentionally not evaluated here: it belongs to the
	 * inventory, not the world. Call `TryPlaceBlock` with `bConsumeItem` for the authoritative
	 * check, or query the quick-slot system yourself.
	 *
	 * @return Success when the world-side gates pass, otherwise the first failing gate.
	 */
	UFUNCTION(BlueprintCallable, Category = "World Generation|Placement")
	EPlaceBlockResult CanPlaceAtVoxel(
		const FIntVector& Voxel,
		uint8 BlockID,
		bool bPlayerInitiated,
		const FVector& ReachOrigin,
		const FVector& ReachTarget) const;

	/** Global voxel index of a world location (floor division, §4.1). */
	UFUNCTION(BlueprintPure, Category = "World Generation|Placement")
	FIntVector ResolveVoxelFromWorld(const FVector& WorldLocation) const;

	/** All registered POI instances, for debug and UI. */
	UFUNCTION(BlueprintPure, Category = "World Generation|POI")
	TArray<FPOIInstance> GetPOIs() const;

	/**
	 * Placement voxel derived from a crosshair hit (§4.2): recover the hit voxel by stepping
	 * 0.25 blocks inward, then step one full voxel along the dominant axis of the normal.
	 */
	UFUNCTION(BlueprintPure, Category = "World Generation|Placement")
	FIntVector ResolvePlacementVoxel(const FVector& ImpactPoint, const FVector& ImpactNormal) const;

	/** Block edge length in Unreal units (100 by default, ADR-0001). */
	UFUNCTION(BlueprintPure, Category = "World Generation|Placement")
	float GetBlockScale() const { return BlockScale; }

	/** Cooldown between two successful player placements, in seconds (G4, §3.9). */
	UFUNCTION(BlueprintPure, Category = "World Generation|Placement")
	float GetPlaceCooldown() const { return PlaceCooldown; }


protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	FVoxelNoise Noise;
	TMap<FChunkCoord, AChunkActor*> ActiveChunks;
	TSet<FChunkCoord> GeneratingChunks;
	TArray<FChunkCoord> GenerationQueue;

	/** Plain terrain result computed on a worker, awaiting Game Thread publication. */
	struct FPendingTerrainGen
	{
		FChunkCoord Coord;
		TWeakObjectPtr<AChunkActor> Chunk;
		TSharedPtr<FVoxelTerrainResult> Result;
		TFuture<void> Future;
	};
	TArray<FPendingTerrainGen> PendingTerrainGens;

	/** Bound the worker queue so fast travel cannot pile up thousands of results. */
	static constexpr int32 MaxPendingTerrainGens = 128;

	/** True when a worker terrain pass is already running for this chunk. */
	bool IsTerrainGenerationPending(const FChunkCoord& Coord) const;

	/** One snapshot mesh job per chunk; repeated requests coalesce instead of piling up. */
	TSet<FChunkCoord> PendingSnapshotMeshCoords;

	/** Chunks that requested another mesh while their job was already in flight. */
	TSet<FChunkCoord> DirtySnapshotMeshCoords;

	/** Worker mesh built from an immutable snapshot; published only if the revision matches. */
	struct FPendingSnapshotMesh
	{
		FChunkCoord Coord;
		TWeakObjectPtr<AChunkActor> Chunk;
		TSharedPtr<FVoxelChunkSnapshot> Snapshot;
		TSharedPtr<FVoxelMeshResult> Result;
		TFuture<void> Future;
	};
	TArray<FPendingSnapshotMesh> PendingSnapshotMeshes;

	FChunkCoord CurrentPlayerChunkCoord;
	bool bHasPlayerCoord = false;

	/** Spawn gate: false until the player is standing on collision-ready terrain. */
	bool bWorldSpawnReady = false;
	bool bPlayerReleased = false;
	double WorldSpawnGateStartSeconds = 0.0;
	double LastPlayerRescueSeconds = -10.0;
	double NextChunkAuditSeconds = 0.0;

	/** Ticket-derived chunk domains. Player tickets are rebuilt whenever streaming updates. */
	FChunkTicketManager ChunkTickets;

	/** Max chunk meshes rebuilt per streaming tick when a rendering setting changes them all. */
	static constexpr int32 MaxChunkRemeshesPerTick = 8;

	/** Global pool of torch point lights (max 16, shadowless). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> TorchLightPool;

	/** Maximum number of torch lights alive at once. */
	static constexpr int32 MaxTorchLights = 16;

	/** In-use flags parallel to TorchLightPool. */
	TArray<bool> TorchLightInUse;

	void InitializeTorchLightPool();

	// ==================== LIGHT & POWER (internal) ====================

	void TickPower(float DeltaTime);

	/** Scan loaded chunks once for a Generator block when none is registered. */
	void FindGeneratorVoxel();

	bool HasCoalNearGenerator() const;

	/** Remove one Coal Ore block next to the generator without drops or debris. */
	bool ConsumeCoalNearGenerator();

	/** Write a block and remesh without drops, debris, noise or item consumption. */
	bool SetBlockSilently(const FIntVector& Voxel, uint8 BlockID);

	/** Re-evaluate torch/lamp light-pool acquisition on every loaded chunk. */
	void RefreshPowerLights();

	float PowerTickAccumulator = 0.0f;
	bool bPowerStateDirty = false;

	/** Battery charges in EU, keyed by world voxel. Persisted in World.dat v4+. */
	TMap<FIntVector, float> BatteryCharges;

	/** Cables reachable from any active source, and lamps supplied by that network. */
	TSet<FIntVector> PoweredCables;
	TSet<FIntVector> NetworkPoweredLamps;

	/** Lamps the current EU allocation supplies; everything else in the network is shed. */
	TSet<FIntVector> PoweredLamps;
	TSet<FIntVector> ShedLamps;

	/** EU/s the active generator spends on lamps and leaves for charging. */
	float GeneratorLoadEU = 0.0f;
	float GeneratorSurplusEU = 0.0f;

	/** EU/s charged into / drawn from each tracked battery during the current power step. */
	TMap<FIntVector, float> BatteryChargeRateEU;
	TMap<FIntVector, float> BatteryDischargeRateEU;

	/** True after the first rebuild; before that, lamps fall back to the legacy field test. */
	bool bPowerNetworkValid = false;

	/** Rebuild the cable network and allocate EU to lamps, batteries and shedding. */
	void RebuildPowerNetwork();

	/** Apply the rates computed by RebuildPowerNetwork and refresh lights on transitions. */
	void TickBatteries(float DeltaSeconds);

	FIntVector DebugLampVoxel = FIntVector(-1, -1, -1);
	FIntVector DebugBatteryVoxel = FIntVector(-1, -1, -1);
	TArray<TPair<FIntVector, uint8>> DebugPowerOriginalBlocks;

	/** True when GeneratorVoxel identifies a live Generator block (X may be negative). */
	bool bGeneratorRegistered = false;

	/** Loaded chunks are scanned once for a Generator after load; placement registers directly. */
	bool bGeneratorScanDone = false;

	/** Chunks waiting for a full remesh after a setting that changes face culling. */
	TArray<FChunkCoord> RemeshQueue;

	TMap<uint8, FBlockTextureData> BlockTextureCache;
	TSet<uint8> TransparentBlockIDs;

	/** Work measured during the previous Tick; reset at the top of every Tick. */
	FVoxelFrameStats LastFrameStats;

	FString WorldSavePath;

	/** State read from World.dat at BeginPlay, applied to the player on the first valid tick. */
	FWorldSaveData LoadedSaveData;
	bool bHasLoadedSaveData = false;
	bool bPendingPlayerRestore = false;

	void InitializeBlockCache();

	/** Read the persisted render distance from GameUserSettings.ini, falling back to the current value. */
	void LoadRenderDistanceSetting();

	/** Write the current render distance to GameUserSettings.ini. */
	void SaveRenderDistanceSetting() const;

	/** Returns the durability of the block, read from Block_DataTable. Falls back to 1.0f if not found. */
	float GetBlockDurabilityFromTable(uint8 BlockID) const;

	/** Read the persisted leaf rendering mode from GameUserSettings.ini, falling back to the current value. */
	void LoadFastLeavesSetting();

	/** Write the current leaf rendering mode to GameUserSettings.ini. */
	void SaveFastLeavesSetting() const;

	/** Read the persisted wind strength from GameUserSettings.ini, falling back to the current value. */
	void LoadWindStrengthSetting();

	/** Write the current wind strength to GameUserSettings.ini. */
	void SaveWindStrengthSetting() const;

	/** Push the current wind strength into MPC_World so every material reading it follows. */
	void ApplyWindStrengthSetting() const;

	/** Queue every active chunk for a full remesh (used when face culling rules change). */
	void QueueFullRemesh();

	/** Rebuild a bounded number of queued chunk meshes per tick. */
	void ProcessRemeshQueue();

	void UpdateChunkStreaming();
	void ProcessGenerationQueue();

	/** Drain revision-validated snapshot mesh jobs (mdw.Voxel.AsyncSnapshotMesh). */
	void ProcessCompletedSnapshotMeshes();

	/** Queue a neighbour remesh instead of rebuilding it inside the current tick. */
	void QueueNeighborRemesh(const FChunkCoord& Coord);

	/** Drain the neighbour remesh queue under the generation budget. */
	void ProcessNeighborRemeshes();

	/** Launch the snapshot mesh job for a chunk (or fall back to UpdateMesh). */
	void BeginSnapshotMesh(AChunkActor* Chunk);

	/** Build/copy the cached rendering lookup tables. */
	void EnsureMeshLookupCache() const;

	mutable TArray<int32> MeshFaceTextureCache;
	mutable TArray<uint8> MeshTransparentCache;
	mutable TArray<uint8> MeshIsotropicCache;
	mutable bool bMeshLookupCacheValid = false;

	TArray<FChunkCoord> PendingNeighborRemeshes;
	TSet<FChunkCoord> PendingNeighborRemeshSet;

	AChunkActor* SpawnChunk(const FChunkCoord& Coord);
	void GenerateChunkData(AChunkActor* Chunk, bool bImmediateMesh = false);

	/** Freeze the pawn (no input, no gravity) while spawn terrain is being prepared. */
	void FreezePlayerForSpawn(APawn* Pawn, APlayerController* PC);

	/** Throttled 1 Hz progress line while the loading gate is waiting for the ring. */
	void LogLoadProgress();

	/**
	 * Freeze the pawn while the chunk under it has no cooked collision, so fast movement
	 * cannot outrun the streaming ring and fall through a generated-but-uncollided chunk.
	 */
	void GuardPlayerCollision();

	bool bPlayerCollisionWait = false;
	FVector LastSafePlayerLocation = FVector::ZeroVector;

	double NextLoadTraceSeconds = 0.0;

	/** Generate and mesh the 5x5 area around a chunk before the player is placed. */
	void EnsureSpawnChunksAround(const FChunkCoord& Coord);

	/** Place the pawn on solid, collision-ready ground, stepping up until the capsule is free. */
	bool PlacePawnAtSafeSpawn(APawn* Pawn, const FVector& DesiredLocation);

	/** Try to finish the spawn gate; safe to call every tick until it succeeds. */
	void TryCompleteWorldSpawn();

	/** Release movement/look and the loading screen once the full ring is ready. */
	void ReleasePlayerAfterLoad();

	/** Last-resort recovery for a pawn that fell below the world. */
	void RescueFallenPlayer();

	/** Detect and repair active chunks with missing data or missing meshes. */
	void AuditActiveChunks();

	/** Unfreeze the pawn, restore its state and release the loading screen. */
	void CompleteWorldSpawn(APawn* Pawn, APlayerController* PC);

	void NotifyLoadingScreenWorldReady();

	/** True while the full-screen loading widget is visible (menu-to-game travel). */
	bool IsLoadingScreenActive() const;

	/** Snapshot the generator's terrain parameters into plain worker-safe inputs. */
	FVoxelTerrainSettings BuildTerrainSettings() const;

	/**
	 * Publish a computed terrain result: stage blocks, add trees/village/POI/saved deltas,
	 * copy pending data to the chunk and launch its mesh. Game Thread only.
	 * bImmediateMesh is reserved for the spawn pre-generation, where collision must exist on
	 * the same frame; streamed chunks use the regular snapshot mesh path.
	 */
	void PublishGeneratedChunk(
		AChunkActor* Chunk,
		const FVoxelTerrainResult& Result,
		bool bImmediateMesh = false);

	/** Launch the worker terrain pass for a freshly spawned chunk. */
	void LaunchAsyncTerrainGeneration(AChunkActor* Chunk);

	/** Drain completed worker terrain passes under the generation budget. */
	void ProcessCompletedTerrainGens();
	void StampPOIInChunk(AChunkActor* Chunk);
	void UpdateNeighborChunkMeshes(const FChunkCoord& CenterCoord, bool bQueueOnly = false);

	EBiomeType GetBiomeAt(int32 WorldX, int32 WorldY) const;

	/**
	 * Single source of truth for the biome classification fields. Both the hard biome
	 * lookup and the smooth cross-fade sample through here, so a texture fade can never
	 * drift away from the contour where the surface block actually flips.
	 */
	void SampleBiomeFields(int32 WorldX, int32 WorldY, float& OutContinental, float& OutTemp, float& OutMoisture) const;

	/** Noise-modulated half-width of the cross-fade band, so the fade distance varies organically. */
	float GetBiomeBlendBand(int32 WorldX, int32 WorldY) const;

	/** Hard biome classification from already-sampled fields (mirrors the historical thresholds). */
	EBiomeType ClassifyBiomeFields(float Continental, float Temp, float Moisture) const;

	/** Smooth desert factor from already-sampled fields. */
	float DesertBlendFromFields(int32 WorldX, int32 WorldY, float Temp, float Moisture) const;

	/**
	 * @param DesertBlend  Smooth desert factor from GetDesertBlendAt(); negative means
	 *                     "derive a hard 0/1 value from Biome" (legacy behaviour).
	 */
	int32 GetTerrainHeight(int32 WorldX, int32 WorldY, EBiomeType Biome, float DesertBlend = -1.0f) const;
	void GenerateTree(AChunkActor* Chunk, int32 LocalX, int32 LocalY, int32 SurfaceZ, EBiomeType Biome);
	void GenerateVillageHouse(AChunkActor* Chunk, int32 CenterX, int32 CenterY, int32 SurfaceZ);

	void SpawnBlockItemDrop(const FVector& WorldLocation, uint8 DroppedBlockID);

	// ==================== BLOCK PLACEMENT (private pipeline) ====================

	/**
	 * A crosshair trace kept between `TraceForBlock` and `PlaceBlock`.
	 *
	 * `PlaceBlock` receives a world location from Blueprint, but the ten-gate pipeline needs the
	 * *voxel* and the *face*, which the location alone cannot recover reliably. The cache also
	 * carries the impact point so G1 measures reach against the real target instead of the voxel
	 * centre.
	 */
	struct FPlacementTraceCache
	{
		bool bValid = false;
		double TimeSeconds = 0.0;
		FIntVector BreakVoxel = FIntVector::ZeroValue;
		FIntVector PlaceVoxel = FIntVector::ZeroValue;
		uint8 HitBlockID = 0;
		FVector HitNormal = FVector::UpVector;
		FVector HitPoint = FVector::ZeroVector;
	};

	/** Crosshair trace shared by `TraceForBlock` and `PlaceBlock`. */
	FPlacementTraceCache PlacementTrace;

	/** World seconds of the last successful commit, for G4. */
	double LastPlaceTimeSeconds = -1000.0;

	/** Result of the most recent placement attempt. */
	EPlaceBlockResult LastPlacementResult = EPlaceBlockResult::NoTarget;

	/**
	 * Runs the placement pipeline and, on success, commits the world transaction.
	 *
	 * @param Voxel          Target voxel.
	 * @param BlockID        Block to place.
	 * @param Meta           Attachment / rotation metadata.
	 * @param bPlayerInitiated True to apply the player-only gates (G1 reach, G3 item, G4 cooldown).
	 * @param bConsumeItem   Decrement the matching quick slot on success.
	 * @param ReachOrigin    Camera location for G1; ignored when `bPlayerInitiated` is false.
	 * @param ReachTarget    Point the reach is measured to (the impact point).
	 */
	/** G10 — true when any pawn capsule (player or mob) overlaps the voxel. */
	bool AnyPawnOverlapsVoxel(const FIntVector& Voxel) const;

	/** G3 — consumes one item from the selected quick slot (GDD §3.8). */
	bool ConsumePlacementItem(uint8 BlockID);

	/**
	 * Resolves the attachment direction of an attaching block, or `BadAttach`.
	 *
	 * `MetaHint` is the caller's suggested attachment (0..4, the torch encoding). It is used
	 * only when it names a face that really carries a support block; otherwise the first
	 * supported face (floor first) wins. The resolved direction is then checked against
	 * `bAllowWallTorches` / `bAllowCeilingTorches`, so a disabled mount fails with BadAttach.
	 */
	EPlaceBlockResult ResolveAttachDirection(const FIntVector& Voxel, uint8 BlockID, uint8 MetaHint, FIntVector& OutAttachDir) const;

	/** Plays the placement cue at the voxel and fires `OnBlockPlaced`. */
	void PlayPlacementFeedback(const FIntVector& Voxel, uint8 BlockID, uint8 Meta);

	/** `SFX_Torch` for a torch, `SFX_BlockPlace_<Material>` otherwise. */
	FName GetPlacementCueName(uint8 BlockID) const;

	/** Fires `OnNoiseEmitted` with the loudness of this placement. */
	void EmitPlacementNoise(const FIntVector& Voxel, uint8 BlockID);

	/** Pops the attached blocks (torches) whose support just disappeared, recursively. */
	void CascadeSupportLoss(const FIntVector& Voxel, int32 Depth);

	/** Remeshes the owning chunk and any chunk touching a voxel on a chunk border. */
	void RemeshVoxelNeighbourhood(const FIntVector& Voxel);

	/** Chunk containing a world column, or null when it is not streamed in. */
	AChunkActor* FindChunkAt(int32 WorldX, int32 WorldY) const;

	/** Voxel metadata of a world voxel, 0 when the chunk is not loaded. */
	uint8 GetBlockMetaAt(int32 WorldX, int32 WorldY, int32 WorldZ) const;

	/** `BreakBlockAtVoxel` body; `bPlayerInitiated` gates tool durability consumption. */
	bool BreakBlockAtVoxelInternal(int32 VoxelX, int32 VoxelY, int32 VoxelZ, uint8& OutDroppedBlockID, bool bPlayerInitiated);

	// ==================== CAVE PASS ====================

	/** Per-biome cave density, resolved from `CaveProfileTable` on the game thread. */
	TMap<EBiomeType, FCaveBiomeProfile> CaveProfileCache;

	/** Resolves `CaveProfileTable` into `CaveProfileCache` so the worker thread never touches a UObject. */
	void RebuildCaveProfileCache();

	/** Biome profile of a biome, falling back to `FCaveRules::GetDefaultProfile`. */
	const FCaveBiomeProfile& GetCaveProfile(EBiomeType Biome) const;

	/**
	 * Carves the archetypes (A-D) of the cave pass into a chunk under generation.
	 *
	 * Runs on the generation worker: it reads `Noise`, `CaveParams` and `CaveProfileCache` (all
	 * immutable during generation) and writes through `AChunkActor::SetBlockGenerated`. It must
	 * never touch a UObject, a world query or a member scratch buffer shared with another chunk.
	 *
	 * @param ColumnBiome  Flat `[X * CHUNK_SIZE_Y + Y]` biome grid of the chunk.
	 * @param ColumnHeight Flat `[X * CHUNK_SIZE_Y + Y]` terrain height grid of the chunk.
	 */
	void CarveCaves(
		AChunkActor* Chunk,
		const FChunkCoord& Coord,
		const EBiomeType* ColumnBiome,
		const int32* ColumnHeight);

	/** Carves the single sinkhole entrance of a chunk, if the chunk won the candidate roll. */
	void TryCarveCaveEntrance(
		AChunkActor* Chunk,
		const FChunkCoord& Coord,
		const EBiomeType* ColumnBiome,
		const int32* ColumnHeight);

	/** Writes mineshaft timber, torches and barrels, and dungeon shells and loot. */
	void CarveCaveStructures(
		AChunkActor* Chunk,
		const FChunkCoord& Coord,
		const EBiomeType* ColumnBiome,
		const int32* ColumnHeight);

	/**
	 * Records the carving archetype of a voxel in `AChunkActor::CaveTag`, when tagging is on.
	 *
	 * `CaveTag` is a plain `TArray<uint8>`, not a reflected property, and the chunk under
	 * generation is owned exclusively by the generation pass — exactly the same contract as
	 * `SetBlockGenerated`/`PendingBlockData`. That is what keeps this call legal on the worker.
	 */
	void TagCaveVoxel(AChunkActor* Chunk, int32 LocalX, int32 LocalY, int32 LocalZ, ECaveArchetype Archetype) const;


	/** Tracked strike normal and impact point for directional Chaos destruction debris */
	FVector LastTargetedHitNormal = FVector::UpVector;
	FVector LastTargetedHitPoint = FVector::ZeroVector;

	UPROPERTY(Transient)
	TObjectPtr<ABlockHighlightActor> BlockHighlightActor = nullptr;

	/** Crack overlays mirroring the active mining interaction, keyed by voxel. Maintained by the Blueprint bridge. */
	TMap<FIntVector, TWeakObjectPtr<ABlockCrackActor>> BlockCrackOverlays;

	/** Spawns (or reuses) the crack overlay at a voxel coordinate. Returns null if spawn fails. */
	ABlockCrackActor* SpawnOrGetCrackOverlay(const FIntVector& VoxelCoord, uint8 BlockID);

	/** Forwards UMiningQueueSystem::OnBlockMiningCompleted onto the world-scope OnBlockMiningCompleted delegate. */
	UFUNCTION()
	void HandleBlockMiningCompleted(const FIntVector& VoxelCoord, uint8 BlockID);

	void UpdateTargetBlockHighlight();
	void EnsureDestroySystemConfigured();
	bool bDestroySystemConfigured = false;
	void EnsureDropItemBound();
	void HandleDropItemAction();
	bool bDropItemBound = false;
	void EnsureMeleeBound();
	void UpdateMeleeInputConsumption();
	void HandleMeleeAction();
	bool bMeleeBound = false;

	UPROPERTY()
	TObjectPtr<UInputAction> MeleeBreakAction;

	TWeakObjectPtr<APlayerController> MeleeController;
	TWeakObjectPtr<UEnhancedInputComponent> MeleeInputComponent;

	// Persistence helpers
	FString GetChunkSaveFilePath(const FChunkCoord& Coord) const;
	void SaveChunkDelta(AChunkActor* Chunk);
	bool LoadChunkDelta(AChunkActor* Chunk);

	/** Read World.dat into LoadedSaveData; world-level state is applied immediately. */
	bool LoadWorldState();

	/** Gather the live player/time/inventory state and write World.dat. */
	bool SaveWorldState();

	/** Apply the deferred player half of a loaded save once the pawn and vitals exist. */
	void ApplyLoadedPlayerState();

	// Backward-compatibility mirror for active mining tasks
	UPROPERTY(Transient)
	TArray<FMiningTask> ActiveMiningTasks;
};
